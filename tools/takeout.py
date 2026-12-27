#!/usr/bin/env python3
"""Makes the two files that cannot be in the repository, because they are the game's own drawings, out of your own zanacex.rom:
   listing/font8.bin (39 letters) and listing/shapes.bin (511 sprites as the Amiga shows them, for tools/mkart.py to paint).
tools/shapes.txt says where in the ROM the pieces of each sprite are and which colours they get; the rest is what bob(), light(),
shipbob() and flamebob() in amiga/native.c and amiga/glue.s do.   takeout.py [rom]"""
import hashlib, os, struct, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM = '23e702084e3031158a50a0560746767bbc1b7bee'
FONT, SHAPES = '07d1d1a2631595372fe0b31797a77cbd6b437f22', '4e9ceca9c2324efaa46c5070c58f19fa6789d22f'
STRIPS = 0x1863d                                                # the colours of the sprites that have one for each line
NARROW = ((255, 0, 1, 2, 4, 5, 6, 7, 8, 9, 11, 13, 15, 255, 255, 255), (255, 255, 0, 2, 4, 5, 6, 7, 8, 10, 12, 15, 255, 255, 255, 255))      # the ship leans: which column goes where

# a shape: 16 rows of [plane 0, 1, 2, 3, outline], 16 bits each
def meet(v, w, pair): return (w >> pair - 32 if pair > 32 else w << 32 - pair) & 0xffff & v
def bob(p, x, strip, q, y, pair):
    """one sprite p in colour x or, if there is a strip, in a colour for each line, and a second one, q, in colour y over it"""
    out = []
    for r in range(16):
        c = strip[r] & 15 if strip else x; v = p[r] << 8 | p[16 + r]; w = q[r] << 8 | q[16 + r]
        if strip and not c: v = 0
        if pair > 1: w = meet(v, w, pair)                       # they are not in the same place: only where they meet
        if not c: v = 0
        out.append([(v if c >> b & 1 else 0) | (w if y >> b & 1 else 0) for b in range(4)] + [v | w])
    return out
def light(im):
    """light from the upper left: edges get a neighbouring colour"""
    if sum(1 for r in im if r[4]) < 9: return im                # shots stay as they are
    up = 0; out = []
    for r, (p0, p1, p2, q3, a) in enumerate(im):
        if a:
            dn = im[r + 1][4] if r < 15 else 0; p3 = ~q3; e = a & ~(dn & a << 1) & a >> 1 & a >> 2; h = a & ~(up & a >> 1) & ~e
            x7 = p0 & p1 & p2 & p3 & e; x6 = ~p0 & p1 & p2 & p3; x1 = p0 & ~p1 & ~p2 & p3 & e; x5 = p0 & ~p1 & p2 & p3 & h; x = x6 & e
            p0, p1, p2, q3 = (p0 | x6 & (e | h)) & ~x1, p1 & ~(x7 | x) | x5, p2 & ~x, q3 | x1
        out.append([v & 0xffff for v in (p0, p1, p2, q3)] + [a]); up = a
    return out
def lean(im, v):
    """the ship in a turn, v: 0 and 1 to one side, 2 and 3 to the other"""
    turn = lambda x: sum((x >> (c if v & 2 else 15 - c) & 1) << (i if v & 2 else 15 - i) for i, c in enumerate(NARROW[v & 1]) if c != 255)
    down = (0x18, 0x30, 0x1800, 0xc00)[v]; up = (0, 0x3000, 0, 0xc)[v]; dark = (0x78, 0x70, 0x1e00, 0xe00)[v]; mid = 0xffff & ~(down | up); above = [0] * 5; out = []
    for r in range(16):
        o = []
        for w in range(5):
            x = turn(im[r][w]); o.append(x & mid | above[w] & down | (turn(im[r + 1][w]) & up if r < 15 else 0)); above[w] = x
        o[1] &= ~(o[0] & o[2] & ~o[3] & dark); out.append(o)
    return out
def flame(n):
    """the fire of the engine: seven sizes, each flickering in four steps. Not from the ROM: the original has none"""
    size, v = n >> 2, n & 3; long = 2 * size + (0, 1, 2, 1)[v]; out = [[0] * 5 for _ in range(16)]
    middle = lambda k: sum(0x8000 >> i for i in range(8 - k, 8 + k))
    for r in range(min(long, 16)):
        left = long - r; wide = 3 if left > 6 else 2 if left > 2 else 1; o = middle(wide); i = middle(wide - 1); c = 0x180 if 3 * r < long else 0
        out[r] = [0, 0, 0, o, o] if left <= 2 or v & 1 and left == 5 else [o & ~i | c, i | c, i | c, 0, o]
    return out

def letters(rom):
    """8 x 8 with four bits a pixel in the ROM; one bit is enough here"""
    return b''.join(bytes(sum(1 << 7 - x for x in range(8) if rom[a + 4 * r + x // 2] >> (0 if x & 1 else 4) & 15) for r in range(8))
                    for a in [0x100a5 + 32 * i for i in range(29)] + [0x104c5 + 32 * i for i in range(10)])
def shapes(rom):
    out = b''
    for line in open(os.path.join(R, 'tools/shapes.txt')):
        f = line.split('#')[0].split()
        if not f: continue
        if f[0] == 'flame': im = flame(int(f[1]))
        else:
            p, x, q, y, pair, turn = (int(v, 0) for v in f)
            im = light(bob(rom[p:p + 32], x, rom[STRIPS + 16 * (x - 32):][:16] if x >= 32 else None, rom[q:q + 32] if q else bytes(32), y, pair))
            if turn >= 0: im = lean(im, turn)
        out += b''.join(struct.pack('>4H', *r[:4]) for r in im)
    return out

def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(R, 'zanacex.rom')
    if not os.path.exists(path): sys.exit('%s is missing: it has to be your own copy of the game' % path)
    rom = open(path, 'rb').read(); sha = lambda b: hashlib.sha1(b).hexdigest()
    if sha(rom) != ROM: sys.exit('%s is not the expected version (sha1 %s, wanted %s)' % (path, sha(rom), ROM))
    os.makedirs(os.path.join(R, 'listing'), exist_ok=True)
    for name, b, want in (('font8.bin', letters(rom), FONT), ('shapes.bin', shapes(rom), SHAPES)):
        if sha(b) != want: sys.exit('%s came out wrong: please report this' % name)
        open(os.path.join(R, 'listing', name), 'wb').write(b); print('listing/%s: %d bytes, as it should be' % (name, len(b)))
if __name__ == '__main__': main()
