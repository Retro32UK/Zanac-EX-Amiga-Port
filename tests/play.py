#!/usr/bin/env python3
"""Whole game on both processors, frame by frame (needs zanacex.rom).   play.py [seed] [frames] [start area] [png prefix]"""
import random, zlib, struct
from common import *
seed = int(sys.argv[1]) if len(sys.argv) > 1 else 1
N = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
area = int(sys.argv[3]) if len(sys.argv) > 3 else 1
pic = sys.argv[4] if len(sys.argv) > 4 else None
tag = 'play%d' % os.getpid()
import contextlib, io
with contextlib.redirect_stdout(io.StringIO()):
    p, tr = T.main(LISTING, os.path.join(BUILD, tag + '.s'))
raw, syms = link(tag, os.path.join(BUILD, tag + '.s'), os.path.join(ROOT, 'runtime/runtime.s'), os.path.join(ROOT, 'tests/testrt.s'))
for f in os.listdir(BUILD):
    if f.startswith(tag):
        os.remove(os.path.join(BUILD, f))
l = ctypes.CDLL(os.path.join(BUILD, 'play.so'))
g = lambda t, n: t.in_dll(l, n)
rom = open(os.path.join(ROOT, 'zanacex.rom'), 'rb').read()
ctypes.memmove(g(ctypes.c_ubyte * 0x20000, 'rom'), rom, 0x20000)
ctypes.memmove(ctypes.addressof(g(ctypes.c_ubyte * 0x40000, 'low')) + 0x10000, raw, len(raw))
g(ctypes.c_uint32, 'a_vec').value = syms['z_vectors']
g(ctypes.c_uint32, 'a_start').value = syms[tr.label((7, 0x4100))]
g(ctypes.c_uint32, 'a_wait').value = syms[tr.label((7, 0x4B2A))]
g(ctypes.c_uint32, 'a_irq').value = syms['t_irq']
l.start(ctypes.c_uint32(seed * 7919 + 1))
ram, ram2 = g(ctypes.c_ubyte * 0x4000, 'ram_z'), g(ctypes.c_ubyte * 0x4000, 'ram_m')
joy = g(ctypes.c_ubyte, 'joy')
msg = lambda: g(ctypes.c_char * 4000, 'msg').value.decode()


def png(path):
    """The visible page of the simulated screen, with sprites, scroll and palette (no split: the status bar is left out)."""
    m = bytes(g(ctypes.c_ubyte * (0x20000 + 64 + 32), 'mm'))
    v, r, pal = m[:0x20000], m[0x20000:0x20040], m[0x20040:0x20060]
    col = [((pal[2 * i] >> 4 & 7) * 36, (pal[2 * i + 1] & 7) * 36, (pal[2 * i] & 7) * 36) for i in range(16)]
    sc = ram[0x88] if r[0] & 16 else r[23]
    pg = 0 if r[0] & 16 else (r[2] >> 5) & 3
    px = [[(v[pg * 0x8000 + ((y + sc) & 255) * 128 + (x >> 1)] >> (0 if x & 1 else 4)) & 15 for x in range(256)] for y in range(212)]
    at, pt = 0xFE00, (r[6] & 0x3f) << 11
    for s in range(31, -1, -1):
        y, x, n = v[at + 4 * s], v[at + 4 * s + 1], v[at + 4 * s + 2] & 0xfc
        if 0xD8 in [v[at + 4 * q] for q in range(s + 1)]:
            continue
        for j in range(16):
            yy = (y + 1 + j - sc) & 255
            c = v[at - 512 + 16 * s + j]
            for i in range(16):
                b = v[pt + 8 * n + j + (16 if i > 7 else 0)] >> (7 - (i & 7)) & 1
                xx = x + i - (32 if c & 128 else 0)
                if b and yy < 212 and 0 <= xx < 256 and c & 15:
                    px[yy][xx] = c & 15
    raw = b''.join(b'\0' + b''.join(bytes(col[c]) * 2 for c in row) for row in px for _ in (0, 1))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 512, 424, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))


rng = random.Random(seed)
play, state, areas = [], 0, set()
prof = g(ctypes.c_uint64 * 0x20000, 'prof')
prof_on = g(ctypes.c_int, 'prof_on')
hold = 0
for f in range(N):
    alive = ram[0x400] == 0x81
    if f % 8 == 0:
        if alive:
            joy.value = rng.choice([0, 1, 2, 4, 8, 5, 9, 6, 10]) | (0x10 if f & 8 else 0) | (0x20 if rng.random() < .3 else 0)
        else:
            joy.value = 0x10 if f & 8 else 0
    if not play and area > 1:             # CONTINUE from that area
        for m in (ram, ram2):
            m[0x4f], m[0x43] = 1, area
    if f % 64 == 0 and play:              # never run out of ships, so that later areas are reached
        ram[0x12] = ram2[0x12] = 3
    prof_on.value = alive and not ram[0x10] & 0x80
    r = l.frame()
    if r:
        print('seed %d frame %d %s %s' % (seed, f, {1: 'STOPPED', 2: 'DIFF'}[r], msg()))
        sys.exit(1)
    if alive and not ram[0x10] & 0x80:
        play.append(f)
        areas.add(ram[0x81])
    if pic and f % (N // 12) == 0:
        png('%s%05d.png' % (pic, f))
A = lambda n: g(ctypes.c_uint32 * 200000, n)
cm, ci, cz, zi = A('cyc_main'), A('cyc_isr'), A('cyc_z80'), A('cyc_zisr')
seen = g(ctypes.c_ubyte * 0x20000, 'seen')
with open(os.path.join(BUILD, 'cover_play%d_%d.txt' % (seed, area)), 'w') as fh:
    fh.writelines('%d %d\n' % k for k in p.order if seen[k[0] << 14 | (k[1] & 0x3fff)])
q = lambda a, x: sorted(a)[min(len(a) - 1, int(len(a) * x))]
print('seed %d: %d frames identical, %d of them in play, areas %s, score %s' % (seed, N, len(play), sorted(areas), bytes(ram[0xbf8:0xbfc][::-1]).hex()))
if play:
    for n, a in (('68000 logic', cm), ('68000 interrupt', ci), ('Z80 logic', cz), ('Z80 interrupt', zi)):
        v = [a[f] for f in play]
        print('  %-16s median %7d  95%% %7d  99%% %7d  max %7d' % (n, q(v, .5), q(v, .95), q(v, .99), max(v)))
    both = [cm[f] + ci[f] for f in play]
    print('  68000 total      median %7d  95%% %7d  99%% %7d; over a PAL frame (141,876): %.1f%% of frames' % (q(both, .5), q(both, .95), q(both, .99), 100 * sum(x > 141876 for x in both) / len(both)))
    # by routine: cycles between one name and the next
    names = sorted((a, n) for n, a in syms.items() if a < 0x40000)
    tot, j = {}, 0
    for i in range(0x20000):
        if prof[i]:
            while j + 1 < len(names) and names[j + 1][0] <= 2 * i:
                j += 1
            tot[names[j][1]] = tot.get(names[j][1], 0) + prof[i]
    if '-v' in sys.argv or os.environ.get('PROF'):
        for n, v in sorted(tot.items(), key=lambda x: -x[1])[:45]:
            print('   %6d %s' % (v / len(play), n))
    bank = {}
    for n, v in tot.items():
        bank[n[:3]] = bank.get(n[:3], 0) + v // len(play)
    print('  per frame by bank:', bank)
