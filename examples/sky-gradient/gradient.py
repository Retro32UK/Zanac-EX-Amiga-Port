#!/usr/bin/env python3
"""Makes a sky for the Amiga: one background colour for every line, set by the copper.

    gradient.py                          the sunset of the title of Zanac EX, 256 lines from line $2c
    gradient.py --keys "0:002 100:317 255:fb6" --lines 256 --top 0x2c --reg 0x180 --out mysky

Writes  sky.i          the copper list for assemblers (dc.w), 12-bit colours: any Amiga
        sky_aga.i      the same with 24-bit colours: AGA only
        sky.h          both lists as C arrays, and the plain colours of every line
        sky.png        what it looks like: left 12 bits plain, middle 12 bits as made here, right 24 bits (needs Pillow)
Needs nothing but Python 3. Take it, change it, use it in your own game."""
import argparse

# line: colour. The first is the A500's sky of the title, the second the A1200's. Lines 212 and up lie below the horizon
OCS = "0:002 40:103 100:317 150:639 185:b4a 205:f85 211:fb6 212:628 218:215 235:102"
AGA = "0:02030f 45:0d0a35 100:35166b 145:73309a 178:b9488f 198:f07a5a 211:ffc266 212:7c3a80 218:3a1f66 235:0c0a30"

def keys(text):
    """'0:002 40:103' to [(line, (r, g, b))], each part 0 to 255"""
    out = []
    for k in text.split():
        line, c = k.split(':')
        out.append((int(line), tuple(int(v, 16) * 17 for v in c) if len(c) == 3 else tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))))
    return sorted(out)

def stretch(ks, lines):
    """fit the keys to a sky of this many lines"""
    last = ks[-1][0]; return [(l * (lines - 1) / last, c) for l, c in ks]

def at(ks, y):
    """the exact colour of line y, between the two keys around it"""
    if y <= ks[0][0]: return ks[0][1]
    for (a, ca), (b, cb) in zip(ks, ks[1:]):
        if y <= b: return tuple(p + (q - p) * (y - a) / (b - a) for p, q in zip(ca, cb))
    return ks[-1][1]

def plain12(ks, lines):
    return [sum(int(round(v / 17)) << s for v, s in zip(at(ks, y), (8, 4, 0))) for y in range(lines)]

def soft12(ks, lines, carry=.5):
    """12-bit colours without broad bands: what rounding takes away from a line, or adds to it, is passed on to the next line.
       So between two shades the lines alternate, more and more of the new one. Red, green and blue do it on their own, so they
       do not all step on the same line. carry: 0 is plain rounding, 1 passes on everything, which is rougher. The game uses .5"""
    err = [0, 0, 0]; out = []
    for y in range(lines):
        c = 0
        for i, v in enumerate(at(ks, y)):
            want = v / 17 + err[i] * carry; n = max(0, min(15, int(round(want)))); err[i] = want - n; c = c << 4 | n
        out.append(c)
    return out

def full24(ks, lines):
    return [tuple(max(0, min(255, int(round(v)))) for v in at(ks, y)) for y in range(lines)]

def wait(y):
    """copper: wait for the left end of raster line y, before anything can be seen of it"""
    return [(y & 255) << 8 | 0x07, 0xfffe]

def copper(colours, top, reg, aga=False, bplcon3=0x0c00):
    """a list of (register, value) and waits, as words. No end: the rest of your list may follow"""
    out = []; old = None; low = top < 256
    for n, c in enumerate(colours):
        y = top + n
        if y >= 256 and low: out += [0xffdf, 0xfffe]; low = False      # the copper counts to 255 only: wait for the end of line 255, then begin again at 0
        if c == old: continue                                           # nothing changes: no work for the copper
        old = c; out += wait(y)
        if aga:                                                         # first the upper four bits of each part, then, with LOCT set, the lower four
            r, g, b = c; hi = (r >> 4) << 8 | (g >> 4) << 4 | b >> 4; lo = (r & 15) << 8 | (g & 15) << 4 | b & 15
            out += [0x106, bplcon3, reg, hi, 0x106, bplcon3 | 0x200, reg, lo]
        else: out += [reg, c]
    return out + ([0x106, bplcon3] if aga else [])

def asm(words, name, note):
    s = '; %s\n%s:\n' % (note, name)
    for i in range(0, len(words), 8): s += '\tdc.w\t' + ','.join('$%04x' % w for w in words[i:i + 8]) + '\n'
    return s

def carray(words, name):
    return 'const unsigned short %s[%d] = {\n%s\n};\n' % (name, len(words), ',\n'.join('    ' + ', '.join('0x%04x' % w for w in words[i:i + 8]) for i in range(0, len(words), 8)))

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); n = lambda v: int(v, 0)
    p.add_argument('--keys', help='line:colour ..., 3 or 6 hex digits; for both kinds of machine'); p.add_argument('--lines', type=n, default=256); p.add_argument('--top', type=n, default=0x2c, help='raster line of the first colour')
    p.add_argument('--reg', type=n, default=0x180, help='colour register: 0x180 is colour 0'); p.add_argument('--bplcon3', type=n, default=0x0c00, help='your own BPLCON3, for the AGA list'); p.add_argument('--carry', type=float, default=.5); p.add_argument('--out', default='sky')
    a = p.parse_args(); assert a.top + a.lines <= 312, 'a PAL picture ends at raster line 312'
    k12, k24 = (stretch(keys(a.keys or k), a.lines) for k in (OCS, AGA)); c12 = soft12(k12, a.lines, a.carry); c24 = full24(k24, a.lines)
    o = copper(c12, a.top, a.reg); g = copper(c24, a.top, a.reg, True, a.bplcon3)
    info = '%d lines from raster line %d, made by gradient.py' % (a.lines, a.top)
    open(a.out + '.i', 'w').write(asm(o, 'sky_copper', info)); open(a.out + '_aga.i', 'w').write(asm(g, 'sky_copper', info + '; 24 bits, AGA only'))
    open(a.out + '.h', 'w').write('/* %s */\n' % info + carray(o, 'sky_copper') + carray(g, 'sky_copper_aga') + carray(c12, 'sky_colour'))
    print('%s: %d bytes of copper list, AGA %d bytes' % (info, 2 * len(o), 2 * len(g)))
    try: from PIL import Image
    except ImportError: raise SystemExit('no Pillow: no picture')
    im = Image.new('RGB', (3, a.lines)); x12 = lambda c: tuple((c >> s & 15) * 17 for s in (8, 4, 0)); pl = plain12(k12, a.lines)
    for y in range(a.lines): im.putpixel((0, y), x12(pl[y])); im.putpixel((1, y), x12(c12[y])); im.putpixel((2, y), c24[y])
    im.resize((720, 2 * a.lines), 0).save(a.out + '.png')
