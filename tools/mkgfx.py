#!/usr/bin/env python3
"""Tables for the Amiga graphics mode (amiga/enhance.c): build/gfx.bin
   54 x 3 x 16 words: a red, green or blue level at one of 54 heights of the picture, as part of a colour
   54 + 54 words: the sky and the logo of the title; then the title: copper list, clouds, help; and the bullets"""
import os, random, struct, sys
from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rows = [1, 5, 9, 13] + [17 + 4 * i for i in range(50)]; o = b''
for n, r in enumerate(rows):
    jig = .22 if n & 1 else -.22
    f = .68 + .58 * r / 211; h = max(0, .20 - .30 * r / 211)
    for z, s in ((0, 8), (0, 4), (4, 0)):
        for v in range(16): o += struct.pack('>H', max(0, min(15, int(round(v * f * (1 - h) + (z * h if v or z else 0) + (jig if v else 0))))) << s)
def ramp(keys, r):
    for (a, ca), (b, cb) in zip(keys, keys[1:]):
        if a <= r <= b: return sum(int(round((ca >> s & 15) + ((cb >> s & 15) - (ca >> s & 15)) * (r - a) / (b - a))) << s for s in (8, 4, 0))
SKY = [(0, 0x002), (50, 0x104), (110, 0x317), (160, 0x639), (195, 0xa4a), (215, 0xe76)]
LOGO = [(0, 0xfd0), (32, 0xfd0), (37, 0xffd), (49, 0xfe6), (57, 0xfb2), (61, 0xc60), (65, 0x830), (69, 0xfc4), (77, 0xfd6), (89, 0xe82), (215, 0xe82)]
for k in (SKY, LOGO):
    for r in rows: o += struct.pack('>H', ramp(k, r + 1))

# ---- the title: a copper list with a sky of its own colour on every line, clouds in the sprites, a line of help below the picture
TOP = 0x42
BANDS = [(2, 18, 8), (24, 12, 8), (40, 20, 4), (64, 26, 4), (94, 34, 2), (132, 38, 2), (174, 36, 2), (213, 22, 1)]     # first row, rows, clouds
TONES = [(0x88b, 0xbbd, 0xfff), (0x327, 0x43a, 0x65c), (0x438, 0x74b, 0xa7d), (0x649, 0x96c, 0xdae), (0x74a, 0xb7c, 0xfce),
         (0x739, 0x94a, 0xc6b), (0x437, 0x749, 0xb6a), (0xfff, 0x102, 0xfc4)]
def level(keys, r, s):
    for (a, ca), (b, cb) in zip(keys, keys[1:]):
        if a <= r <= b: return (ca >> s & 15) + ((cb >> s & 15) - (ca >> s & 15)) * (r - a) / (b - a)
sky = [(0, 0x002), (40, 0x103), (100, 0x317), (150, 0x639), (185, 0xb4a), (205, 0xf85), (212, 0xfb6)]
err = {8: 0, 4: 0, 0: 0}; line = []
for r in range(236):
    c = 0
    for s in err:
        v = (level(sky, r, s) if r < 212 else level([(212, 0x628), (218, 0x215), (236, 0x102)], r, s)) + err[s] * .5
        n = max(0, min(15, int(round(v)))); err[s] = v - n; c |= n << s
    line.append(c)
L = [0x100, 0x4200, 0x108, 120, 0x10a, 120] + [w for i in range(8) for w in (0xe0 + 2 * i, 0)] + [0x18a, 0, 0x18c, ramp(LOGO, 0), 0x180, line[0]]
def tones(b): return [w for k in range(3) for q in range(4) for w in (0x1a2 + 8 * q + 2 * k, TONES[b][k])]
L += [w for i in range(16) for w in (0x120 + 2 * i, 0)]       # sprites, filled in by the program
L += [0x1fc, 0, 0x106, 0x0c00, 0x10c, 0x11, 0x8e, 0x4271, 0x90, 0x2ec9, 0x92, 0x38, 0x94, 0xd0]      # wider than the game, and down to the help
L += [0x182, 0, 0x184, 0, 0x186, 0]             # the picture's own, which the help below it changes; filled in by the program
L += tones(0); todo = []
for r in range(1, 236):
    y = TOP + r; m = []
    if line[r] != line[r - 1]: m += [0x180, line[r]]
    if r < 212 and ramp(LOGO, r) != ramp(LOGO, r - 1): m += [0x18c, ramp(LOGO, r)]
    if r == 212: m += [0x182, 0xfff, 0x184, 0xfc5, 0x186, 0x102]
    for b in range(1, 7):
        if r == BANDS[b - 1][0] + BANDS[b - 1][1]: todo = tones(b)
    m += todo[:8]; todo = todo[8:]; assert len(m) <= 12
    if y == 256: L += [0xffdf, 0xfffe]
    if m: L += [(y & 255) << 8 | 0x07, 0xfffe] + m          # all of it before the beam comes back on the left
    L += [(y & 255) << 8 | 0x25, 0xfffe, 0x110, 0]          # without this no sprite shows left of the picture or below it
    if r == 211: L += [(y & 255) << 8 | 0xdb, 0xfffe, 0x100, 0x2200, 0xe0, 0, 0xe2, 0, 0xe4, 0, 0xe6, 0]     # the help: two planes of their own, wherever the picture above has slid to
L += [0xffff, 0xfffe]
o += struct.pack('>H', len(L)) + struct.pack('>%dH' % len(L), *L)
random.seed(1986)
BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
def cloud(w, h, puffs):                             # heaps of round puffs lit from the upper left, thinning out below
    im = Image.new('P', (w, h), 0); px = im.load(); c = []; base = h - max(3, h // 5)
    for k in range(puffs):
        x = w * (k + .5) / puffs + random.uniform(-1, 1) * w / puffs / 2; lim = max(0, 1 - ((x - w / 2) / (w / 2)) ** 2)
        top = lim ** .8 * random.uniform(.55, 1) * (base - 2)
        rr = max(2.2, min(h * random.uniform(.17, .30), w / 5)); y = base - rr * .5
        while y > base - top + rr * .6 or y == base - rr * .5:
            c.append((min(max(x + random.uniform(-2, 2), rr), w - 1 - rr), max(y, rr), rr * random.uniform(.85, 1.15))); y -= rr * .8
    c.sort(key=lambda q: q[1])
    for y in range(h):
        for x in range(w):
            d = (BAYER[y % 4 * 4 + x % 4] - 7.5) / 16; hit = None
            for cx, cy, rr in c:
                dx, dy = (x - cx) / rr, (y - cy) / (rr * .85)
                if dx * dx + dy * dy <= 1: hit = -.35 * dx - .62 * dy
            if hit is None:
                if base - 2 <= y and any(abs(x - cx) < rr * 1.25 and cy + rr > base - 3 for cx, cy, rr in c) and (y - base) / (h - base) < .55 + d: px[x, y] = 1
                continue
            v = .55 * hit + .75 * (1 - y / base) - .12 + .34 * d
            px[x, y] = 3 if v > .42 else 2 if v > .08 else 1
    return im
G = {'A': '01110 10001 11111 10001 10001', 'B': '11110 10001 11110 10001 11110', 'C': '01111 10000 10000 10000 01111', 'E': '11111 10000 11110 10000 11111',
     'F': '11111 10000 11110 10000 10000', 'G': '01111 10000 10011 10001 01111', 'H': '10001 10001 11111 10001 10001', 'I': '01110 00100 00100 00100 01110',
     'L': '10000 10000 10000 10000 11111', 'M': '10001 11011 10101 10001 10001', 'N': '10001 11001 10101 10011 10001', 'O': '01110 10001 10001 10001 01110',
     'P': '11110 10001 11110 10000 10000', 'R': '11110 10001 11110 10010 10001', 'S': '01111 10000 01110 00001 11110', 'T': '11111 00100 00100 00100 00100',
     'U': '10001 10001 10001 10001 01110', 'X': '10001 01010 00100 01010 10001', '1': '00100 01100 00100 00100 01110', '2': '11110 00001 01110 10000 11111',
     '3': '11110 00001 00110 00001 11110', ' ': '00000 00000 00000 00000 00000',
     'D': '11110 10001 10001 10001 11110', 'J': '00111 00010 00010 10010 01100', 'K': '10001 10010 11100 10010 10001', 'Q': '01110 10001 10101 10010 01101',
     'V': '10001 10001 10001 01010 00100', 'W': '10001 10001 10101 11011 10001', 'Y': '10001 01010 00100 00100 00100', 'Z': '11111 00010 00100 01000 11111',
     '0': '01110 10011 10101 11001 01110', '4': '10010 10010 11111 00010 00010', '5': '11111 10000 11110 00001 11110', '6': '01111 10000 11110 10001 01110',
     '7': '11111 00001 00010 00100 00100', '8': '01110 10001 01110 10001 01110', '9': '01110 10001 01111 00001 11110', ':': '00000 00100 00000 00100 00000',
     '.': '00000 00000 00000 00000 00100', '-': '00000 00000 01110 00000 00000', '!': '00100 00100 00100 00000 00100', '+': '00100 00100 11111 00100 00100'}
G.update({'@': '01110 10111 10111 10000 01111', '/': '00001 00010 00100 01000 10000', ',': '00000 00000 00000 00100 01000', '(': '00010 00100 00100 00100 00010', ')': '01000 00100 00100 00100 01000'})
FONT = ' 0123456789:.-!+ABCDEFGHIJKLMNOPQRSTUVWXYZ@/,()'
open(R + '/build/font.h', 'w').write('static const u8 glyph[%d][5] = {%s};\n' % (len(FONT), ', '.join('{%s}' % ', '.join(str(int(r, 2)) for r in G[c].split()) for c in FONT)))
def words(im, i, y): return [sum((im.getpixel((16 * i + k, y)) >> p & 1) << (15 - k) for k in range(16)) for p in (0, 1)]
sheets = []
for b, (y, h, n) in enumerate(BANDS):
    im = Image.new('P', (128, h), 0)
    if b == 0:
        for i in range(16): im.putpixel((i * 8 + random.randrange(8), random.randrange(h)), random.choice([1, 2, 3, 3]))
        for i in range(3):
            x, yy = 16 * random.randrange(8) + random.randrange(2, 14), random.randrange(2, h - 2); [im.putpixel((x + a, yy + c), v) for a, c, v in ((0, 0, 3), (1, 0, 1), (-1, 0, 1), (0, 1, 1), (0, -1, 1))]
    elif b < 7:
        w = 128 // n
        for i in range(n): im.paste(cloud(w, h - (i * 3 % 5 if n > 2 else 4 * i), 4 if w < 32 else 6 if w < 64 else 9), (i * w, i * 3 % 5 if n > 2 else 4 * i))
    sheets.append(im)
for i in range(8):                                  # one after another: the eight sprites, each with all its bands
    for b, (y, h, n) in enumerate(BANDS):
        y0 = TOP + y; y1 = y0 + h; x = 0xa0 + 64 + 16 * i
        o += struct.pack('>2H', (y0 & 255) << 8 | x >> 1, (y1 & 255) << 8 | (y0 >> 8) << 2 | (y1 >> 8) << 1 | x & 1)
        for yy in range(h): o += struct.pack('>2H', *words(sheets[b], i, yy))
    o += bytes(4)
# bullets: two kinds, 7 rows
for big in (('0022200', '0222220', '2211122', '2211122', '2211122', '0222220', '0022200'), ('0033300', '0333330', '3311133', '3311133', '3311133', '0333330', '0033300')):
    for row in big: o += struct.pack('>2H', *[sum((int(v) >> p & 1) << (15 - k) for k, v in enumerate(row)) for p in (0, 1)])
# clouds that drift over the ground: thin, so that nothing hides behind them. Two of 64 x 64; a long before each sprite and one after
wis = []
for g in range(2):
    im = Image.new('P', (64, 64), 0); px = im.load(); random.seed(31 + g)
    pf = [(random.triangular(12, 52, 32), random.triangular(12, 52, 32), random.uniform(7, 13)) for _ in range(9)]
    for y in range(64):
        for x in range(64):
            v = max(0, 1 - ((x - 32) / 31) ** 2 - ((y - 32) / 31) ** 2) ** .5 * sum(max(0, 1 - ((x - a) ** 2 + ((y - b) * 1.25) ** 2) / (rr * rr * 2)) for a, b, rr in pf) * .30
            if v > .08 and x % 4 == 2 * (y & 1): px[x, y] = 1 if v < .26 else 2 if v < .5 else 3          # an even mesh in three tones: the program makes them a little lighter than the ground
    wis.append(im)
    for i in range(4): o += bytes(4) + b''.join(struct.pack('>2H', *words(im, i, y)) for y in range(64)) + bytes(4)
open(R + '/build/gfx.bin', 'wb').write(o)
if len(sys.argv) > 1:                               # a picture of the clouds
    im = Image.new('RGB', (256, 236)); q = im.load()
    for b, (y, h, n) in enumerate(BANDS):
        for yy in range(h):
            for x in range(256):
                v = sheets[b].getpixel((x % 128, yy)); q[x, y + yy] = tuple(((TONES[b][v - 1] if v else line[y + yy]) >> s & 15) * 17 for s in (8, 4, 0))
    im.resize((768, 708), 0).save(sys.argv[1])
