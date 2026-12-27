#!/usr/bin/env python3
"""Translate the Zanac-Ex listing (all banks) into one 68000 source file.

    translate.py <disassembly dir> <output.s>
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from z80to68k import Program, Translator, Override, ALL, NONE, num

BANKS = (0, 1, 2, 3, 4, 6, 7)


def overrides(p, pad=0, amiga=False):
    """pad: fill every jump table up to this many entries (used by the tests)."""
    ov = {}
    lab = Translator(p).label
    idx = {k: n for n, k in enumerate(p.order)}

    def after(k):
        n = p.order[idx[k] + 1]
        assert n[0] == k[0]
        return n

    def words(b, a, end=None):
        r = []
        while p.data[b].get(a, ('',))[0] == 'w' and (end is None or a < end):
            r.append(p.data[b][a][1])
            a += 2
        return r

    def table(name, b, ws):
        lines, ks = [name + ':'], []
        for w in ws:
            k = (b if 0x8000 <= w < 0xC000 else 7, w)
            if k in p.ins:
                ks.append(k)
                lines.append('.long\t' + lab(k))
            else:
                lines.append('.long\tz_unreach\t| %04x' % w)
        lines += ['.long\tz_unreach'] * (pad - len(ws))
        return lines, ks

    dead = lambda end: Override(['jbsr\tz_unreach'], end=end, use=NONE, externs=['z_unreach'])
    # --- helpers that read data placed after the call: every call site is handled instead
    ov[7, 0x456C] = dead(0x4572)
    ov[7, 0x46ED] = dead(0x46FB)
    ov[7, 0x4FC6] = dead(0x4FCC)
    ov[0, 0x802E] = dead(0x803D)
    pinta = [k for k, n in p.names.items() if n == 'pinta_texto'][0]
    nt = ns = 0
    for k in p.order:
        i = p.ins[k]
        if i.op != 'call' or k in ov:
            continue
        v = p.value(i, i.args[-1])
        if v in (0x402E, 0x4FC6):
            r = after(k)
            ov[k] = Override(['move.w\t#%d,%%d2' % (k[1] + 3 - (0x10000 if k[1] >= 0x8000 else 0)), 'jbsr\t' + lab(pinta)],
                             end=r[1], succ=[r], calls=[pinta], ret=r)
            nt += 1
        elif v in (0x4025, 0x46ED):
            r = after(k)
            name = 'tbl_%02x_%04x' % k
            t, ks = table(name, k[0], words(k[0], k[1] + 3, r[1]))
            assert ks, k
            ov[k] = Override(['lea\t%s,%%a0' % name, 'jra\tz_salta'] + t, end=r[1], succ=ks, use=NONE, externs=['z_salta'])
            ns += 1
    # --- cross-bank call through IY
    svc = set()
    for n, k in enumerate(p.order):
        i = p.ins[k]
        if i.op != 'ld' or i.args[0] != 'iy' or i.args[1].startswith('('):
            continue
        a = p.value(i, i.args[1])
        if not 0x8000 <= a < 0xC000:
            continue
        # the bank is loaded into D close by, before or after
        near = [p.ins[q] for q in sorted(p.order[max(0, n - 12):n + 4], key=lambda q: abs(q[1] - k[1])) if q[0] == k[0]]
        bank = None
        for j in near:
            if j.op == 'ld' and j.args[0] in ('d', 'de') and num(j.args[1]) is not None:
                bank = num(j.args[1]) >> (8 if j.args[0] == 'de' else 0)
                if (bank, a) in p.ins and bank != 7:
                    break
                bank = None
        if bank is None or (bank, a) not in p.names:
            raise SystemExit('which bank? %s %s' % (k, i.text))
        svc.add((bank, a))
    svc = sorted(svc)
    ov[7, 0x46D0] = Override(['jra\tz_pide'], end=0x46ED, calls=svc, ret='dead', use=ALL, externs=['z_pide'])
    # --- interrupt entry and exit: the native handler saves and restores everything
    ov[7, 0x4BEE] = Override(['| the return address into the BIOS is not there'], end=0x4BEF, succ=[(7, 0x4BEF)])
    ov[7, 0x4E1A] = Override(['rts'], end=0x4E29, use=NONE)
    if amiga:                           # drawn natively, see amiga/
        ov[7, 0x4BEE] = Override(['jbsr\tz_frame'], end=0x4DC3, succ=[(7, 0x4DC3)], externs=['z_frame'])
        ov[7, 0x4E39] = Override(['jbsr\tz_hell', 'moveq\t#0,%d0', 'move.b\t%d0,-0x3f88(%a5)', 'move.b\t%d0,-0x3fa4(%a5)'], end=0x4E40, succ=[(7, 0x4E40)], use=NONE, externs=['z_hell'])
        ov[7, 0x54D0] = Override(['jra\tz_cells'], end=0x5559, ret='dead', use=NONE, externs=['z_cells'])
        ov[7, 0x4627] = Override(['jra\tz_cmd'], end=0x4661, ret='dead', use=NONE, externs=['z_cmd'])
        # frame interrupt off and on: one bit
        ov[7, 0x4514] = Override(['bclr\t#5,-0x0c20(%a5)', 'rts'], end=0x451F, ret='dead', use=NONE)
        ov[7, 0x451F] = Override(['bset\t#5,-0x0c20(%a5)', 'rts'], end=0x4528, ret='dead', use=NONE)
        # asking for a sound must not be cut short by the music itself (di / ei)
        for a, w in ((0xABEA, 0x4000), (0xABEE, 0xC000), (0xAD48, 0x4000), (0xAD6E, 0xC000)):
            ov[0, a] = Override(['move.w\t#0x%04x,0xdff09a' % w], end=a + 1, succ=[(0, a + 1)])
        # the object loop, going fast over free slots
        ov[7, 0x4E5A] = Override(['1:', 'lea\t(%a5,%d3.w),%a0', 'move.b\t1(%a0),%d7', 'lsl.w\t#8,%d7', 'move.b\t(%a0),%d7', 'addq.w\t#2,%d3',
                                  'lea\t(%a5,%d7.w),%a2', 'move.b\t(%a2),%d0', 'jne\t2f', 'sub.w\t#256,%d1', 'cmp.w\t#256,%d1', 'jcc\t1b',
                                  'bset\t#5,-0x0c20(%a5)', 'jra\t' + lab((7, 0x4E82)), '2:', 'move.w\t%d1,-(%sp)', 'move.w\t%d3,-(%sp)', 'bset\t#5,-0x0c20(%a5)'],
                                 end=0x4E6D, succ=[(7, 0x4E6D), (7, 0x4E82)], use=NONE, push=2)
    # --- object dispatcher
    # (type 0 is a free slot and never gets here; the table proper starts at type 1)
    t, ks = table('objtab', 6, [0] + words(6, 0x8100))
    assert len(t) > 90
    zt = ['objadr:'] + ['.word\t%d' % (w - 0x10000) for w in [0x8000] + words(6, 0x8100)]
    zt += ['.word\t0'] * (pad + 1 - len(zt))
    # BC, DE, HL and A leave with what the original leaves there: some objects do use it
    ov[7, 0x4E6D] = Override(['moveq\t#0,%d7', 'move.b\t%d0,%d7', 'add.b\t%d7,%d7', 'lea\tobjadr,%a0', 'move.w\t(%a0,%d7.w),%d3',
                              'move.b\t%d3,%d0', 'move.w\t#0x4e7e,%d1', 'move.w\t#0x80fe-0x10000,%d2',
                              'add.w\t%d7,%d7', 'lea\tobjtab,%a0',
                              'move.l\t(%a0,%d7.w),%a0', 'jsr\t(%a0)', 'jra\t' + lab((7, 0x4E7E))] + zt + ['.even'] + t,
                             end=0x4E7E, succ=[(7, 0x4E7E)], calls=sorted(set(ks)), ret=(7, 0x4E7E), use=NONE)
    # --- music order dispatcher (the pushed return address must be a native one)
    t, ks = table('mustab', 0, words(0, 0xA984, 0xA9BA))
    ov[0, 0xA978] = Override(['moveq\t#0,%d7', 'move.b\t%d0,%d7', 'add.b\t%d7,%d7', 'add.w\t%d7,%d7', 'lea\tmustab,%a0',
                              'move.l\t(%a0,%d7.w),%a1', 'pea\t' + lab((0, 0xA96B)), 'move.l\t%a5,%a0', 'cmp.w\t#-16384,%d2', 'bge.s\t1f',
                              'move.l\t%a4,%a0', '1:', 'move.b\t(%a0,%d2.w),%d0', 'jmp\t(%a1)'] + t,
                             end=0xA9BA, calls=sorted(set(ks)), ret=(0, 0xA96B), use=NONE)
    # --- the famous bug: jr nc into its own second byte (0xFF, rst 38h: harmless) and on
    ov[6, 0x90F1] = Override(['| original bug kept: the aim always ends at 0'], end=0x90F3, succ=[(6, 0x90F3)])
    return ov, svc, (nt, ns)


def main(src, out, pad=0, amiga=False):
    p = Program([(b, os.path.join(src, 'src', 'zanacex_b%02d.asm' % b)) for b in BANKS])
    ov, svc, (nt, ns) = overrides(p, pad, amiga)
    t = Translator(p, ov, roots=[(7, 0x4100), (7, 0x4BEE)])
    body = t.run()
    for m in t.warned or []:
        print('warning:', m)
    for m in t.errors:
        print('ERROR:', m)
    head = ['| Generated by tools/translate.py. Do not edit; do not distribute.', '\t.include "macros.i"', '\t.text']
    head += ['\t.globl\t' + n for n in sorted(t.externs)]
    # services reachable by address, one table per bank
    addrs = {a for _, a in svc} | t.dyncalls
    tail = ['\t.globl\tz_vectors', 'z_vectors:']
    tail += ['\t.long\t' + ('vec_%d' % b if b in BANKS and b != 7 else '0') for b in range(8)]
    for b in BANKS:
        if b == 7:
            continue
        tail.append('vec_%d:' % b)
        for a in range(0x8000, max(addrs) + 1):
            tail.append('\t.long\t' + (t.label((b, a)) if (b, a) in svc or a in t.dyncalls and (b, a) in t.blocks else 'z_unreach'))
    glob = ['\t.globl\t' + t.label(k) for k in p.order if k in t.blocks]
    with open(out, 'w') as f:
        f.write('\n'.join(head + glob + body + tail) + '\n')
    print('text sites %d, jump tables %d, services %d' % (nt, ns, len(svc)))
    print(len(p.order), 'instructions;', dict(t.stats))
    print('externals:', ' '.join(sorted(t.externs)))
    return p, t


if __name__ == '__main__':
    p, t = main(*sys.argv[1:3], amiga='amiga' in sys.argv[3:])
    sys.exit(1 if t.errors else 0)
