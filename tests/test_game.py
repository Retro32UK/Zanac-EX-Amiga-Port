#!/usr/bin/env python3
"""Every routine of the game that something calls, on both processors, from random game states.

    test_game.py [first seed] [states per routine] [part/of]

Without a ROM only the code is real: tables are filled with noise (that is enough to compare the two processors).
With zanacex.rom in the project root the whole cartridge is loaded.
"""
import random, collections
from common import *

first = int(sys.argv[1]) if len(sys.argv) > 1 else 1
N = int(sys.argv[2]) if len(sys.argv) > 2 else 200
part, of = map(int, sys.argv[3].split('/')) if len(sys.argv) > 3 else (0, 1)
rom = os.path.join(ROOT, 'zanacex.rom')
tag = 'game%d' % os.getpid()
p, tr = T.main(LISTING, os.path.join(BUILD, tag + '.s'), pad=256)
assert not tr.errors
raw, syms = link(tag, os.path.join(BUILD, tag + '.s'), os.path.join(ROOT, 'runtime/runtime.s'), os.path.join(ROOT, 'tests/testrt.s'))
h = Harness(raw, syms)
noise = random.Random(99)
n = 0
for b in T.BANKS:
    ks = [k for k in p.order if k[0] == b]
    org = 0x4000 if b == 7 else 0x8000
    if os.path.exists(rom):
        h.load(b, 0, open(rom, 'rb').read()[b * 0x4000:(b + 1) * 0x4000])
        continue
    # bank 7 holds the score tables, which must be decimal
    h.load(b, 0, bytes(noise.randrange(10) * 16 + noise.randrange(10) if b == 7 else noise.randrange(256) for _ in range(0x4000)))
    # jump tables are code too
    for a, (kind, v) in p.data[b].items():
        if kind == 'w':
            h.load(b, a - org, bytes((v & 255, v >> 8)))
    run = []
    for k in ks + [None]:
        if run and (k is None or k[1] != run[-1][1] + Z.zlen(p.ins[run[-1]])):
            a0, code = z80asm([(q[1], plain(p, p.ins[q])) for q in run], tag)
            assert len(code) == run[-1][1] + Z.zlen(p.ins[run[-1]]) - a0
            h.load(b, a0 - org, code)
            n += len(code)
            run = []
        if k:
            run.append(k)
for k, o in tr.ov.items():            # texts must end in 0
    if o.end and o.code and 'pinta_texto' in ''.join(o.code) and not os.path.exists(rom):
        h.load(k[0], o.end - 1 - (0x4000 if k[0] == 7 else 0x8000), bytes(1))
drop = (ctypes.c_ubyte * 0x20000).in_dll(h.l, 'dropaf')
for b, a in tr.pops:
    drop[b << 14 | (a & 0x3fff)] = {'af': 1, 'bc': 2, 'hl': 3}.get(p.ins[b, a].args[0], 0)
exact = ctypes.c_int.in_dll(h.l, 'exact')
print('%d bytes of code%s' % (n, ' (whole ROM loaded)' if os.path.exists(rom) else ', tables are noise'))
entries = sorted(k for k in tr.calls if k in p.ins)[part::of]
tot = collections.Counter()
diff, never, rat = [], [], []
for k in entries:
    z0, m0 = h.cycles()
    # once strictly, once against the untouched original (memory and hardware accesses only)
    irq = k == (7, 0x4BEE)
    for exact.value in (1, 0):
        c, r = h.run(k[0], k[1], syms[tr.label(k)], first, N, 4 | (8 if irq or not exact.value else 0), 20000)
        if r is None and not c[0]:
            for n1, bud in ((3000, 3000), (3, 3000000)):
                c, r = h.run(k[0], k[1], syms[tr.label(k)], first, n1, 4 | (8 if irq or not exact.value else 0), bud)
                if c[0] or r is not None:
                    break
        if r is not None:
            break
        if exact.value:
            for i, v in enumerate(c):
                tot[i] += v
            c1 = c
    z1, m1 = h.cycles()
    if z1 > z0:
        rat.append(((m1 - m0) / (z1 - z0), tr.label(k)))
    if r is not None:
        diff.append(k)
        print('DIFF', 'exact' if exact.value else 'plain', tr.label(k), 'seed', r, h.msg[:330])
    elif not c[0]:
        never.append(tr.label(k))
z, m = h.cycles()
cov = (ctypes.c_ubyte * 0x20000).in_dll(h.l, 'cover')
with open(os.path.join(BUILD, 'cover%d.txt' % part), 'w') as f:
    f.writelines('%d %d\n' % k for k in p.order if cov[k[0] << 14 | (k[1] & 0x3fff)])
for f in os.listdir(BUILD):
    if f.startswith(tag):
        os.remove(os.path.join(BUILD, f))
print('%d routines: %d differ, %d never finished; %d runs equal, %d too long, %d left the program' % (len(entries), len(diff), len(never), tot[0], tot[2], tot[3]))
rat.sort()
g = [x for x, n in rat if n.startswith('b06_')]
print('game logic (bank 6): median ratio %.2f; worst %s' % (g[len(g) // 2], ' '.join('%s %.1f' % (n, x) for x, n in rat[-4:])))
print('never:', ' '.join(never))
print('cycles: Z80 %d, 68000 %d, ratio %.2f' % (z, m, m / max(z, 1)))
sys.exit(bool(diff))
