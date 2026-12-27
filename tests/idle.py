#!/usr/bin/env python3
"""The original alone, fast, for hours of play: a ship that cannot be hurt, left alone or steered at random. Says where the game stands still.   idle.py area frames seed [random|weapons]"""
import ctypes, os, random, sys, time
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = R + '/build'; area, N, seed = map(int, sys.argv[1:4]); how = (sys.argv + ['idle'] * 5)[4]
def rom():
    d = bytearray(open(R + '/zanacex.rom', 'rb').read())
    if os.environ.get('FIX'): b = d.find(bytes.fromhex("ddcb007ec24984ddcb00fe")) - 0x2911; d[b + 0xdb:b + 0xdf] = bytes.fromhex('cd4984c9'); d[b + 0x2915:b + 0x2918] = bytes.fromhex('c2db80')      # the friend that leaves over the top: called, not jumped to
    return bytes(d)
l = ctypes.CDLL(B + '/amiga.so'); g = lambda t, n: t.in_dll(l, n); rng = random.Random(seed)
ctypes.memmove(g(ctypes.c_ubyte * 0x20000, 'rom'), rom(), 0x20000)
l.start_amiga(ctypes.c_uint32(seed * 7919 + 1), 0xC01000, 0x10000); m = g(ctypes.c_ubyte * 0x4000, 'ram_z'); joy = g(ctypes.c_ubyte, 'joy'); first = None; same = 0; was = None; seen = {}; t = time.time()
for f in range(N):
    alive = m[0x400] == 0x81 and not m[0x10] & 0x80
    if f % 8 == 0 or not alive: joy.value = (0x30 if f & 8 else 0) if not alive else 0 if how == 'idle' else rng.choice([0, 1, 2, 4, 8, 5, 9, 6, 10]) | (0x30 if f & 8 else 0)
    if first is None: m[0x4f], m[0x43] = 1, area
    if alive:
        first = first or f; m[0x405] |= 0x80; m[0x416] = 0x40; m[0x404] = 2
        if how == 'weapons' and f % 500 == 100: m[0x720:0x740] = (0x53, m[0x401], m[0x402], 0, 0, 1) + (0,) * 16 + (rng.randrange(8),) + (0,) * 9
    t0 = m[0x400]; r = l.zonly()
    if t0 == 0x81 and m[0x400] & 127 == 0x3c and not m[0x10] & 0x80: died = globals().setdefault('died', []); died.append((f, m[0x81], m[0xc0], m[0xc4]))
    seen[m[0x81]] = seen.get(m[0x81], 0) + 1; now = bytes(m[0x400:0x7a0]) + bytes(m[0x80:0xa0]); same = same + 1 if now == was else 0; was = now
    if r or same > 600: print('area', m[0x81], 'STANDS STILL frame', f, 'r', r, g(ctypes.c_char * 4000, 'msg').value.decode(), 'base', m[0xc0], 'time', m[0xc4], 'weapon', m[0x3c], m[0x40], m[0x3e]); break
print('area %d seed %d %s: %d frames, %s, %.0f a second' % (area, seed, how, f + 1, seen, (f + 1) / (time.time() - t)), 'died', globals().get('died', [])[:8])
