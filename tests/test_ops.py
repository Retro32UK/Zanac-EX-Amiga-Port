#!/usr/bin/env python3
"""Every distinct instruction of the game alone, then random programs made of them, against a real Z80 core.

    test_ops.py [seed] [programs per bank] [bank ...]
"""
import os, random, sys
from common import *

seed = int(sys.argv[1]) if len(sys.argv) > 1 else 1
NP = int(sys.argv[2]) if len(sys.argv) > 2 else 700
rng = random.Random(seed)
p = program()
pool = {}
for i in p.ins.values():
    if i.op in ('jp', 'jr', 'call', 'ret', 'djnz', 'daa', 'im', 'ldir', 'pop', 'push') or 'sp' in i.args or '(sp)' in i.args:
        continue
    t = plain(p, i)
    if '(07000h)' in t or '(7000h)' in t or t.startswith('ld iy,(') or i.op == 'nop':
        continue
    pool[t] = i.op
texts = sorted(pool)
BYOP = {}
for t in texts:
    BYOP.setdefault(pool[t], []).append(t)
OPS = sorted(BYOP)
COND = ['z', 'nz', 'c', 'nc']


class Gen:
    def __init__(s, bank):
        s.bank, s.a, s.l, s.tests = bank, 0x8000, [], []

    def put(s, t):
        o, _, a = t.partition(' ')
        i = Z.Ins(s.bank, s.a, o, a.split(',') if a else [], t)
        s.l.append([s.a, t])
        s.a += Z.zlen(i)
        return len(s.l) - 1

    def start(s, name, mode):
        s.tests.append([s.a, name, mode, 0, len(s.l)])

    def end(s):
        s.put('ret')
        s.tests[-1][3] = len(s.l)

    def pick(s):
        # by operation first, so that rare ones turn up as often as loads
        return rng.choice(BYOP[rng.choice(OPS)]) if rng.random() < .5 else rng.choice(texts)

    def body(s, n, depth=0):
        for _ in range(n):
            r = rng.random()
            if r < .78 or depth > 2:
                s.put(s.pick())
            elif r < .90:
                j = s.put('jr %s,00h' % rng.choice(COND))
                s.body(rng.randint(1, 4), depth + 1)
                s.l[j][1] = s.l[j][1].replace('00h', '0%xh' % s.a)
            elif r < .94:
                q = rng.choice(['af', 'bc', 'de', 'hl', 'ix', 'iy'])
                s.put('push ' + q)
                s.body(rng.randint(1, 3), depth + 1)
                s.put('pop ' + q)
            elif r < .97:
                s.put('push bc')
                s.put('ld b,0%xh' % rng.randint(1, 4))
                a = s.a
                s.put('push bc')
                s.body(rng.randint(1, 3), depth + 1)
                s.put('pop bc')
                s.put('djnz 0%xh' % a)
                s.put('pop bc')
            else:
                c = rng.choice([''] + [x + ',' for x in COND])
                j = s.put('jp 0000h')
                a = s.a
                s.body(rng.randint(1, 3), depth + 1)
                if rng.random() < .3:
                    s.put('ret ' + rng.choice(COND))
                    s.put(s.pick())
                s.put('ret')
                s.l[j][1] = 'jp 0%xh' % s.a
                s.put('call %s0%xh' % (c, a))


gens = []
TAG = 'ops%d' % os.getpid()
for bank in [int(x) for x in sys.argv[3:]] or (6, 1):
    g = Gen(bank)
    if bank == 6 or True:
        for t in texts:
            o = pool[t]
            m = (o != 'outi') | (0 if o in ('bit', 'outi', 'in') or t.startswith('add i') else 2)
            if g.a < 0xB000:
                g.start(t, m)
                g.put(t)
                g.end()
        for t in ('dec b', 'dec (ix+005h)', 'or (hl)'):
            for c in ('p', 'm'):
                g.start(t + '/' + c, 3)
                g.put(t); g.put('ret ' + c); g.put('ld a,001h'); g.end()
        for t in ('adc a,(hl)', 'add a,(hl)', 'add a,001h', 'adc a,d'):
            g.start('daa after ' + t, 16)
            g.put('ld a,(de)'); g.put('ld d,(ix+003h)'); g.put(t); g.put('daa'); g.put('ld b,000h')
            g.put('jr nc,0%xh' % (g.a + 4)); g.put('ld b,001h'); g.put('or a'); g.end()
        for n in (1, 5, 300):
            g.start('ldir %d' % n, 1)
            g.put('ld bc,0%04xh' % n); g.put('ldir'); g.end()
        for c in COND:
            g.start('ret ' + c, 3); g.put('ret ' + c); g.put('inc e'); g.end()
    gens.append(g)
    # random programs in as many 16 KB windows as needed
    k = 0
    while k < NP:
        g = Gen(bank)
        while k < NP and g.a < 0xBC00:
            g.start('random %d' % k, 0)
            g.body(rng.randint(4, 14))
            g.end()
            k += 1
        gens.append(g)

bad = total = skipped = 0
for n, g in enumerate(gens):
    if g.a > 0xC000:
        sys.exit('window overflow')
    lst = os.path.join(BUILD, TAG + '.asm')
    with open(lst, 'w') as f:
        f.writelines('\t%s\t\t;%04x\n' % (t, a) for a, t in g.l)
    first, code = z80asm(g.l, TAG)
    assert len(code) == g.a - first, 'length table wrong'
    prog = Z.Program([(g.bank, lst)])
    tr = Z.Translator(prog, roots=[(g.bank, t[0]) for t in g.tests])
    body = tr.run()
    if tr.errors:
        sys.exit('\n'.join(tr.errors[:20]))
    with open(os.path.join(BUILD, TAG + '.s'), 'w') as f:
        f.write('\n'.join(['\t.include "macros.i"', '\t.text'] + body + ['\t.globl z_vectors', 'z_vectors: .space 32']) + '\n')
    raw, syms = link(TAG, os.path.join(BUILD, TAG + '.s'), os.path.join(ROOT, 'runtime/runtime.s'), os.path.join(ROOT, 'tests/testrt.s'))
    h = Harness(raw, syms)
    h.load(g.bank, 0, code)
    noise = random.Random(5)
    h.load(7, 0, bytes(noise.randrange(256) for _ in range(0x4000)))
    for a, name, mode, e, st in g.tests:
        c, r = h.run(g.bank, a, syms[tr.label((g.bank, a))], 1, 150 if name.startswith('random') else 300, mode, 6000)
        total += c[0]
        skipped += c[2] + c[3]
        if r is not None:
            bad += 1
            if bad <= 12:
                print('DIFF bank %d %04x %s seed %d: %s' % (g.bank, a, name, r, h.msg))
                if name.startswith('random') and bad <= 3:
                    print('   ', ' / '.join(t for _, t in g.l[st:e]))
for f in os.listdir(BUILD):
    if f.startswith(TAG):
        os.remove(os.path.join(BUILD, f))
print('%d tests (%d distinct instructions), %d comparisons equal, %d skipped, %d tests differ' % (sum(len(g.tests) for g in gens), len(texts), total, skipped, bad))
sys.exit(bad > 0)
