#!/usr/bin/env python3
"""Draws the intro screen (256 x 212, 16 colours): build/intro.bin = 16 colour words, then interleaved bitplanes."""
import math, os, random, struct, sys
from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 256, 212
# colours as Amiga 0xRGB
PAL = [0x001, 0x113, 0x225, 0x447, 0x88a, 0xfff, 0xd75, 0xfa7, 0x843, 0xc22, 0xf44, 0x711, 0xfd3, 0xa81, 0x3cf, 0x178]
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf'
im = Image.new('P', (W, H), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
random.seed(1986)
for _ in range(110):
    x, y = random.randrange(W), random.randrange(H); im.putpixel((x, y), random.choice([2, 3, 3, 4]))
def font(n, b='-Bold'): return ImageFont.truetype(F % b, n)
def centre(y, t, f, c, shadow=None, img=None):
    q = ImageDraw.Draw(img or im); q.fontmode = '1'
    x = (W - q.textlength(t, font=f)) / 2
    if shadow is not None: q.text((x + 1, y + 1), t, font=f, fill=shadow)
    q.text((x, y), t, font=f, fill=c)
centre(0, 'BUILT WITH', font(9), 4, 1)
centre(9, 'CLAUDE CODE', font(25), 6, 8)
big = im.load()
for y in range(9, 23):                  # lighter top half of the letters
    for x in range(W):
        if big[x, y] == 6: big[x, y] = 7
for x in range(W):                      # snow lying on them
    y = next((y for y in range(9, 26) if big[x, y] in (6, 7)), None)
    if y:
        for k in range(random.choice([1, 2, 2, 3])): big[x, y - 1 + k] = 5
d.line((24, 39, 232, 39), fill=8); d.line((24, 41, 232, 41), fill=2)
# rubber stamp, tilted
s = Image.new('P', (W, 100), 0); q = ImageDraw.Draw(s); q.fontmode = '1'
q.rounded_rectangle((38, 27, 218, 73), 6, outline=9, width=3); q.rounded_rectangle((43, 32, 213, 68), 4, outline=9)
centre(32, '\u2605 CERTIFIED \u2605', font(10), 10, None, s)
centre(42, 'AI SLOP PORT', font(20), 10, None, s)
s = s.rotate(4, resample=Image.NEAREST, fillcolor=0)
sp = s.load()
for y in range(100):
    for x in range(W):
        if sp[x, y] and random.random() > .05: big[x, y + 18] = sp[x, y]    # worn ink
centre(98, 'BOXING DAY CHRISTMAS PORT', font(12), 5, 9)
centre(112, 'LOW EFFORT SLOP PORT BY', font(10), 14, 15)
logo = R + '/assets/retro32.png'
if os.path.exists(logo):                # the real logo, reduced to the colours of this screen
    g = Image.open(logo).convert('RGBA'); g = g.crop(g.getbbox()); g.thumbnail((200, 40), Image.LANCZOS)
    gx, gy = (W - g.width) // 2, 125 + (40 - g.height) // 2
    for y in range(g.height):
        for x in range(g.width):
            r, gr, bl, al = g.getpixel((x, y))
            if al > 127: im.putpixel((gx + x, gy + y), min(range(16), key=lambda i: (r / 17 - (PAL[i] >> 8)) ** 2 + 1.5 * (gr / 17 - (PAL[i] >> 4 & 15)) ** 2 + (bl / 17 - (PAL[i] & 15)) ** 2))
else: centre(128, 'RETRO32', font(28), 5, 15)
centre(164, 'SUPPORT PROPER', font(10), 12, 13)
centre(174, 'AMIGA DEVELOPERS', font(13), 12, 13)
centre(191, 'Original slop port by Karl @ Retro32', font(9, ''), 14); centre(200, 'Full source code will be available on GitHub', font(9, ''), 5)

def save(im, name):
    px = im.load(); out = struct.pack('>16H', *PAL)
    for y in range(H):
        for p in range(4):
            for b in range(32): out += bytes([sum((px[b * 8 + k, y] >> p & 1) << (7 - k) for k in range(8))])
    os.makedirs(R + '/build', exist_ok=True); open(R + '/build/%s.bin' % name, 'wb').write(out)
    if len(sys.argv) > 1:
        im.putpalette([v * 17 for c in PAL for v in (c >> 8, c >> 4 & 15, c & 15)] + [0] * 720); im.convert('RGB').resize((768, 636), 0).save('%s/%s.png' % (sys.argv[1], name))
save(im, 'intro')
# the options: the program colours them. 9 11 13 6 the four lines, 10|1 12|5 14|15 the two choices of each switch
im = Image.new('P', (W, H), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
import sys as _s; _s.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import font8; font8.options(im, ('MSX', 'AMIGA'))
save(im, 'select')
