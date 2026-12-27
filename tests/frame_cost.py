#!/usr/bin/env python3
"""68000 cycles for one pass over all 26 object slots (mueve_objetos, the bulk of a frame's logic)."""
from common import *
import random
p, t = T.main(LISTING, os.path.join(BUILD, 'fc.s'), pad=256)
raw, syms = link('fc', os.path.join(BUILD, 'fc.s'), os.path.join(ROOT, 'runtime/runtime.s'), os.path.join(ROOT, 'tests/testrt.s'))
h = Harness(raw, syms)
n = random.Random(99)
rom = os.path.join(ROOT, 'zanacex.rom')
for b in T.BANKS:
    if os.path.exists(rom):
        h.load(b, 0, open(rom, 'rb').read()[b * 0x4000:(b + 1) * 0x4000])
        continue
    h.load(b, 0, bytes(n.randrange(10) * 17 if b == 7 else n.randrange(256) for _ in range(0x4000)))
    ks = [k for k in p.order if k[0] == b]
    for a, (kind, v) in p.data[b].items():
        if kind == 'w':
            h.load(b, a & 0x3fff, bytes((v & 255, v >> 8)))
    run = []
    for k in ks + [None]:
        if run and (k is None or k[1] != run[-1][1] + Z.zlen(p.ins[run[-1]])):
            a0, code = z80asm([(q[1], plain(p, p.ins[q])) for q in run], 'fc')
            h.load(b, a0 & 0x3fff, code)
            run = []
        if k:
            run.append(k)
ex = ctypes.c_int.in_dll(h.l, 'exact'); ex.value = 0
r = []
for s in range(1, 1500):
    c, bad = h.run(7, 0x4E39, syms[t.label((7, 0x4E39))], s, 1, 12, 60000)
    if c[0]:
        r.append((ctypes.c_uint64.in_dll(h.l, 'cyc_m').value, ctypes.c_uint64.in_dll(h.l, 'cyc_z').value))
r.sort()
print('%d random full object lists: 68000 cycles median %d, 95%% %d, worst %d (a PAL frame has 141,876); Z80 median %d' % (len(r), r[len(r) // 2][0], r[len(r) * 95 // 100][0], r[-1][0], sorted(x[1] for x in r)[len(r) // 2]))
