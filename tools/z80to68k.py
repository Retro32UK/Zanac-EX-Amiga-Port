#!/usr/bin/env python3
"""Static Z80 -> 68000 translator for the commented Zanac-Ex listing.

Register map
  d0.b A   d1.w BC   d2.w DE   d3.w HL   a2 IX   a3 IY (host pointers)
  d6   Z80 flags held in 68000 CCR layout (bit0 C, bit2 Z, bit3 S)
  a5   Z80 address 0 (0x8000-0xFFFF sit below it, so (a5,dn.w) reaches all 64K)
  a4   base for the switchable 0x8000-0xBFFF window (== a5 when bank 6 is in)
  a6   runtime context        d4,d5,d7,a0,a1 scratch
Calls use the native stack (4-byte return addresses); pushes are words.

Flags are kept lazily in the CCR and only spilled to d6 when something is about
to destroy a flag that whole-program liveness analysis says is still needed.
"""
import argparse, collections, os, re, sys

ALL = frozenset('CZS')
NONE = frozenset()
COND = {'z': ('Z', 1), 'nz': ('Z', 0), 'c': ('C', 1), 'nc': ('C', 0), 'm': ('S', 1), 'p': ('S', 0)}
CC = {('Z', 1): 'eq', ('Z', 0): 'ne', ('C', 1): 'cs', ('C', 0): 'cc', ('S', 1): 'mi', ('S', 0): 'pl'}
INV = {'eq': 'ne', 'ne': 'eq', 'cs': 'cc', 'cc': 'cs', 'mi': 'pl', 'pl': 'mi'}
BIT = {'C': 0, 'Z': 2, 'S': 3}
LO = {'c': 'd1', 'e': 'd2', 'l': 'd3', 'a': 'd0'}
HI = {'b': 'd1', 'd': 'd2', 'h': 'd3'}
RR = {'bc': 'd1', 'de': 'd2', 'hl': 'd3'}
IDX = {'ix': 'a2', 'iy': 'a3'}
PAIR = {'b': 'bc', 'c': 'bc', 'd': 'de', 'e': 'de', 'h': 'hl', 'l': 'hl'}
XUSE = {'adc', 'sbc', 'rla', 'rra', 'rl', 'rr'}


class Ins:
    __slots__ = ('b', 'a', 'op', 'args', 'text', 'next', 'note')

    def __init__(s, b, a, op, args, text):
        s.b, s.a, s.op, s.args, s.text = b, a, op, args, text
        s.next = None

    @property
    def k(s):
        return (s.b, s.a)


def num(t):
    t = t.strip()
    m = re.fullmatch(r'0?([0-9a-f]+)h', t)
    if m:
        return int(m[1], 16)
    return int(t) if re.fullmatch(r'\d+', t) else None


class Program:
    """Everything read from the listing: instructions, labels and data blocks."""

    def __init__(s, files):
        s.ins, s.lab, s.names, s.data = {}, {}, {}, {}
        s.order = []
        for b, f in files:
            s.load(b, f)
        for b, a in s.order:
            i = s.ins[b, a]
            s.resolve(i)

    def load(s, b, f):
        pend = []
        for l in open(f, encoding='utf-8'):
            m = re.match(r'^([A-Za-z_]\w*):\s*(equ\s+(\S+))?', l)
            if m:
                if m[2]:
                    s.lab[b, m[1]] = int(m[3], 16)
                else:
                    pend.append(m[1])
                continue
            m = re.match(r'^\t([a-z]+)[ \t]*([^;]*);\s?([0-9a-f]{4})\b', l)
            if not m or m[1] in ('org', 'equ'):
                continue
            a = int(m[3], 16)
            for p in pend:
                s.lab[b, p] = a
                s.names.setdefault((b, a), p)
            pend = []
            t = m[2].strip()
            if m[1] in ('defb', 'defw'):
                v = [num(x) for x in t.split(',')]
                if m[1] == 'defw':
                    s.data.setdefault(b, {}).update({a + 2 * i: ('w', x) for i, x in enumerate(v)})
                else:
                    s.data.setdefault(b, {}).update({a + i: ('b', x) for i, x in enumerate(v)})
                continue
            args = [x.strip() for x in t.split(',')] if t else []
            s.ins[b, a] = Ins(b, a, m[1], args, (m[1] + ' ' + t).strip())
            s.order.append((b, a))

    def value(s, i, t):
        """Number, label, label+n or $+n -> integer (None when it is a register...)."""
        v = num(t)
        if v is not None:
            return v
        m = re.fullmatch(r'(\$|[A-Za-z_]\w*)([+-]\d+)?', t)
        if m:
            base = i.a if m[1] == '$' else s.lab.get((i.b, m[1]))
            if base is not None:
                return (base + int(m[2] or 0)) & 0xFFFF
        return None

    def resolve(s, i):
        pass

    def length(s, i):
        return zlen(i)


def zlen(i):
    o, a = i.op, i.args
    if o in ('jr', 'djnz'):
        return 2
    if o in ('jp', 'call'):
        return 3 if not a[-1].startswith('(') else (1 if a[-1] == '(hl)' else 2)
    t = ','.join(a)
    n = 1
    if 'ix' in t or 'iy' in t:
        n += 1
    if re.search(r'\(i[xy][+-]', t):
        n += 1
    if o in ('bit', 'set', 'res', 'rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', 'srl'):
        return n + 1
    if o in ('ldir', 'lddr', 'neg', 'im', 'in', 'out', 'outi') or t == 'a,r':
        return 2
    if o in ('adc', 'sbc') and a[0] == 'hl':
        return 2
    if o in ('add', 'sub', 'adc', 'sbc', 'and', 'or', 'xor', 'cp') and isimm(a[-1]):
        return n + 1
    if o == 'ld':
        d, x = a
        if re.fullmatch(r'\((?!bc|de|hl|i[xy])[^)]*\)', d) or re.fullmatch(r'\((?!bc|de|hl|i[xy])[^)]*\)', x):
            r = x if d.startswith('(') else d
            return n + 2 + (1 if r in ('bc', 'de', 'sp') else 0)
        if d in ('bc', 'de', 'hl', 'sp', 'ix', 'iy'):
            return n + 2
        if isimm(x):
            return n + 1
    return n


def isimm(t):
    return num(t) is not None


# ------------------------------------------------------------------ flag semantics
def flag_use(i):
    o, a = i.op, i.args
    if o in ('jp', 'jr', 'call') and len(a) == 2 or o == 'ret' and a:
        return frozenset(COND[a[0]][0])
    if o in XUSE or o in ('ccf', 'daa'):
        return frozenset('C')
    if o == 'push' and a[0] == 'af' or o == 'ex' and a[0] == 'af':
        return ALL
    return NONE


def flag_def(i):
    o, a = i.op, i.args
    if o in ('add', 'adc', 'sbc') and a[0] in ('hl', 'ix', 'iy'):
        return frozenset('C') if o == 'add' else ALL
    if o in ('add', 'adc', 'sub', 'sbc', 'and', 'or', 'xor', 'cp', 'neg', 'daa', 'rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', 'srl'):
        return ALL
    if o in ('inc', 'dec'):
        return NONE if a[0] in ('bc', 'de', 'hl', 'ix', 'iy', 'sp') else frozenset('ZS')
    if o == 'bit' or o == 'outi':       # outi: Z and S are never used
        return frozenset('ZS')
    if o in ('rla', 'rra', 'rlca', 'rrca', 'scf', 'ccf'):
        return frozenset('C')
    if o == 'ld' and a == ['a', 'r'] or o == 'in':
        return frozenset('ZS')
    if o == 'pop' and a[0] == 'af' or o == 'ex' and a[0] == 'af':
        return ALL
    return NONE


class Error(Exception):
    pass


class Translator:
    def __init__(s, prog, overrides=None, main_bank=6, fixed_bank=7, strict=True, roots=()):
        s.roots = list(roots)
        s.p, s.main, s.fixed, s.strict = prog, main_bank, fixed_bank, strict
        s.ov = overrides or {}          # (bank, addr) -> Override
        s.out = []
        s.hooks = set()
        s.dyncalls = set()
        s.externs = set()
        s.succ, s.blocks = {}, set()
        s.stats = collections.Counter()

    # -------------------------------------------------------------- names
    def label(s, k):
        n = s.p.names.get(k)
        return 'b%02x_%04x' % k + ('_' + n if n and not re.match(r'L_[0-9A-F]{4}$', n) else '')

    def target(s, i, v):
        """Resolve a code address as seen from instruction i -> key, ('bios',a) or ('dyn',a)."""
        if v < 0x4000:
            return ('bios', v)
        if v < 0x8000:
            return (s.fixed, v)
        if v < 0xC000:
            return ('dyn', v) if i.b == s.fixed else (i.b, v)
        return ('ram', v)

    # -------------------------------------------------------------- control flow graph
    def cfg(s):
        p = s.p
        s.calls = collections.defaultdict(list)     # target -> [return key]
        s.kind = {}
        order = p.order
        banks_dyn = sorted({b for b, _ in order if b != s.fixed})
        for i in p.ins.values():
            n = (i.b, i.a + p.length(i))
            i.next = n if n in p.ins else None
        for k in order:
            i = p.ins[k]
            o, a = i.op, i.args
            ov = s.ov.get(k)
            if ov:
                s.succ[k] = [x for x in ov.succ if x]
                for t in ov.calls:
                    s.calls[t].append(ov.ret)
                s.kind[k] = ('ov', ov)
                s.blocks.update(ov.succ)
                s.blocks.update(ov.calls)
                if ov.ret and ov.ret != 'dead':
                    s.blocks.add(ov.ret)
                continue
            if o in ('jp', 'jr', 'djnz'):
                if a[-1].startswith('('):
                    s.succ[k] = []
                    s.kind[k] = ('dynjump',)
                    continue
                v = p.value(i, a[-1])
                if v is None:
                    raise Error('%s: target %s' % (k, i.text))
                t = s.target(i, v)
                fall = [i.next] if o == 'djnz' or len(a) == 2 else []
                s.kind[k] = ('jump', t)
                s.succ[k] = ([t] if t in p.ins else []) + fall
                if t in p.ins:
                    s.blocks.add(t)
            elif o == 'call':
                t = s.target(i, p.value(i, a[-1]))
                s.kind[k] = ('call', t)
                ts = [t] if t in p.ins else [(b, t[1]) for b in banks_dyn if (b, t[1]) in p.ins and (b, t[1]) in p.names] if t[0] == 'dyn' else []
                for x in ts:
                    s.calls[x].append(i.next)
                    s.blocks.add(x)
                s.kind[k] += (ts,)
                s.succ[k] = [i.next]
                s.blocks.add(i.next)
            elif o == 'ret':
                s.kind[k] = ('ret',)
                s.succ[k] = [i.next] if a else []
            else:
                s.kind[k] = ('',)
                s.succ[k] = [i.next]
        for k in order:
            for t in s.succ[k]:
                if t is None and s.strict:
                    raise Error('falls off the code at %02x:%04x %s' % (*k, p.ins[k].text))
        s.blocks.discard(None)

    def popret(s):
        """Stack tracking: which pops throw away a return address, which rets follow one."""
        p = s.p
        s.pops, s.loose = set(), set()
        for r in s.roots:
            s.calls[r].append(None)
            s.blocks.add(r)
        entries = set(s.calls)
        s.rets = collections.defaultdict(set)      # ret instr -> entries reaching it
        for e in entries:
            seen, st = {}, [(e, 0, False)]
            while st:
                k, d, broke = st.pop()
                if k is None or (k, broke) in seen or k not in p.ins:
                    if (k, broke) in seen and seen[k, broke] != d and s.strict:
                        s.warn('stack depth differs at %02x:%04x' % k)
                    continue
                seen[k, broke] = d
                i = p.ins[k]
                if k not in s.ov:
                    if i.op == 'push':
                        d += 1
                    elif i.op == 'pop':
                        if d == 0:
                            s.pops.add(k)
                            broke = True
                        else:
                            d -= 1
                    elif i.op == 'ret':
                        if d and s.strict:
                            s.warn('ret with %d pushed words at %02x:%04x' % (d, *k))
                        (s.loose.add(k) if broke else s.rets[k].add(e))
                    elif s.kind[k][0] == 'jump' and s.kind[k][1] not in p.ins:
                        (s.loose.add(k) if broke else s.rets[k].add(e))
                for t in s.succ[k]:
                    st.append((t, d + (s.ov[k].push if k in s.ov and t == s.ov[k].succ[0] else 0), broke))

    warned = None

    def warn(s, m):
        s.warned = s.warned or []
        if m not in s.warned:
            s.warned.append(m)

    def liveness(s):
        p, order = s.p, s.p.order
        s.lin = {k: NONE for k in order}
        s.lout = {k: NONE for k in order}
        ch = True
        while ch:
            ch = False
            for k in reversed(order):
                i = p.ins[k]
                kd = s.kind[k]
                L = set()
                for t in s.succ[k]:
                    if t:
                        L |= s.lin[t]
                if kd[0] == 'ov':
                    for t in kd[1].calls:
                        L |= s.lin.get(t, ALL)
                    use, de = kd[1].use, kd[1].defs
                else:
                    use, de = flag_use(i), flag_def(i)
                if kd[0] == 'call':
                    if kd[2]:
                        after = L if len(i.args) == 2 else set()
                        L = set(after)
                        for t in kd[2]:
                            L |= s.lin[t]
                elif kd[0] == 'ret' or kd[0] == 'jump' and kd[1] not in p.ins:
                    if k in s.loose or k not in s.rets:
                        L |= ALL
                    for e in s.rets.get(k, ()):
                        for r in s.calls[e]:
                            L |= NONE if r == 'dead' else s.lin[r] if r else ALL
                elif kd[0] == 'dynjump':
                    L |= ALL
                L = frozenset(L)
                n = frozenset(use | (L - de))
                if n != s.lin[k] or L != s.lout[k]:
                    s.lin[k], s.lout[k] = n, L
                    ch = True

    # -------------------------------------------------------------- emission helpers
    def e(s, t):
        s.out.append('\t' + t)

    def reset(s):
        s.loc = {f: {'d6'} for f in 'CZS'}
        s.reg = {'bc': None, 'de': None, 'hl': None}
        s.azs = False

    def begin(s, i):
        s.i = i
        s.live = s.lout[i.k]
        s.use = flag_use(i)
        s.df = flag_def(i)

    def keep(s):
        return (s.live - s.df) | s.use

    def spill(s, need=None, hold=NONE):
        """Get the needed flags into d6 (all CCR-held ones go together).
        hold: flags about to be read, which must stay readable but may stay in the CCR."""
        need = s.keep() if need is None else need
        inn = {f for f in 'CZS' if 'ccr' in s.loc[f]}
        if not any('d6' not in s.loc[f] for f in need):
            return
        only6 = {f for f in need | hold if f not in inn}
        if any('d6' not in s.loc[f] for f in only6):
            raise Error('lost flag at %s %s need %s have %s' % (s.i.k, s.i.text, sorted(need), s.loc))
        s.stats['spill'] += 1
        if not only6:
            s.e('move.w\t%sr,%d6')
            for f in 'CZS':
                if f not in inn:
                    s.loc[f].discard('d6')      # overwritten; nobody needs it
        else:
            m = sum(1 << BIT[f] for f in inn)
            s.e('move.w\t%sr,%d7')
            s.e('andi.w\t#%d,%%d7' % m)
            s.e('andi.w\t#%d,%%d6' % (~m & 15))
            s.e('or.w\t%d7,%d6')
            for f in 'CZS':
                s.loc[f].discard('ccr')
        for f in inn:
            s.loc[f].add('d6')

    def xpath(s):
        """True when the carry can simply stay in X until an adc/sbc/rotate eats it."""
        if 'x' not in s.loc['C']:
            return False
        i = s.i
        if i.op in XUSE and 'C' not in (s.live - s.df):
            return True
        if not s.xsafe(i):
            return False
        while i.next and i.next not in s.blocks:
            i = s.p.ins[i.next]
            if i.k in s.ov:
                return False
            if i.op in XUSE:
                return 'C' in flag_def(i)
            if not s.xsafe(i):
                return False
        return False

    @staticmethod
    def xsafe(i):
        """Instructions whose translation never touches X."""
        return (i.op == 'ld' and i.args != ['a', 'r'] and not {'ix', 'iy'} & set(i.args) and i.args[0] not in ('(07000h)', '(7000h)')
                or i.op == 'ex' and i.args[0] == 'de')

    def clob(s, fl='CZS', x=False):
        """Announce that the next code destroys these CCR bits (x: also X)."""
        k = s.keep()
        lost = {f for f in fl if f in k and 'd6' not in s.loc[f] and 'ccr' in s.loc[f]}
        if x and 'C' in k and 'd6' not in s.loc['C'] and 'ccr' in s.loc['C']:
            lost.add('C')
        if lost == {'C'} and not x and s.xpath():
            lost = set()
        if lost:
            s.spill(set(k) - ({'C'} if 'C' in k and s.loc['C'] == {'x'} else set()))
        elif x and 'C' in k and s.loc['C'] == {'x'}:
            raise Error('carry only in X at ' + s.i.text)
        for f in fl:
            s.loc[f].discard('ccr')
        if x:
            s.loc['C'].discard('x')
        s.azs = False

    def setf(s, fl, x=False):
        """These flags are now defined by the CCR."""
        for f in fl:
            s.loc[f] = {'ccr'}
        if 'C' in fl and x:
            s.loc['C'].add('x')

    def carry_x(s, z=False):
        """X := carry; with z also Z := 1 so that addx/subx leave a true Z."""
        s.need_x(z)
        s.use = NONE                    # the carry has been picked up

    def need_x(s, z):
        if 'x' in s.loc['C'] and not z:
            return
        if 'd6' not in s.loc['C']:
            if 'ccr' in s.loc['C']:
                s.spill({'C'} | (s.live - s.df))
            else:
                s.e('moveq\t#0,%d7')
                s.e('addx.b\t%d7,%d7')
                s.e('lsl.b\t#4,%d7')
                s.e('ori.b\t#4,%d7')
                s.e('move.w\t%d7,%ccr')
                return
        s.clob(x=True)
        if z:
            s.e('moveq\t#1,%d7')
            s.e('and.b\t%d6,%d7')
            s.e('lsl.b\t#4,%d7')
            s.e('ori.b\t#4,%d7')
            s.e('move.w\t%d7,%ccr')
        else:
            s.e('move.w\t%d6,%d7')
            s.e('lsr.b\t#1,%d7')

    # --- memory
    def window(s, v):
        return 0x8000 <= v < 0xC000

    def abs(s, v):
        base = 'a4' if s.window(v) and s.i.b != s.main else 'a5'
        return '%d(%%%s)' % (v - 0x10000 if v >= 0x8000 else v, base)

    def ptr(s, r, reg='a0'):
        """EA for (bc)/(de)/(hl)."""
        d = RR[r]
        if s.i.b == s.main or s.reg[r] == 'R':
            return '(%%a5,%%%s.w)' % d
        if s.reg[r] == 'W':
            return '(%%a4,%%%s.w)' % d
        s.clob()
        s.e('move.l\t%%a5,%%%s' % reg)
        s.e('cmp.w\t#-16384,%%%s' % d)
        s.e('bge.s\t1f')
        s.e('move.l\t%%a4,%%%s' % reg)
        s.out.append('1:')
        s.stats['pagecheck'] += 1
        return '(%%%s,%%%s.w)' % (reg, d)

    def mem(s, t, reg='a0'):
        """EA for a parenthesised operand, or None."""
        if not t.startswith('('):
            return None
        x = t[1:-1]
        if x in RR:
            return s.ptr(x, reg)
        m = re.fullmatch(r'(i[xy])([+-])(.*)', x)
        if m:
            d = num(m[3])
            return '%d(%%%s)' % (d if m[2] == '+' else -d, IDX[m[1]])
        v = s.p.value(s.i, x)
        if v is None:
            raise Error('operand ' + t)
        return s.abs(v)

    def rd(s, t, dn=False):
        """Readable EA for an 8-bit operand (dn: must be a data register)."""
        if t in LO:
            return '%' + LO[t]
        if t in HI:
            s.clob()
            s.e('move.w\t%%%s,-(%%sp)' % HI[t])
            s.e('move.b\t(%sp)+,%d5')
            return '%d5'
        ea = s.mem(t)
        if ea is None:
            v = num(t)
            if v is None:
                raise Error('operand ' + t)
            ea = '#%d' % v
        if dn:
            s.clob()
            s.e('move.b\t%s,%%d5' % ea)
            return '%d5'
        return ea

    def wr(s, t, src):
        """8-bit register or memory := EA; destroys the CCR."""
        s.clob()
        if t in LO:
            s.e('move.b\t%s,%%%s' % (src, LO[t]))
        elif t in HI:
            r = HI[t]
            s.e('move.b\t%s,-(%%sp)' % src)
            s.e('move.w\t(%sp)+,%d7')
            s.e('move.b\t%%%s,%%d7' % r)
            s.e('move.w\t%%d7,%%%s' % r)
        else:
            raise Error('dest ' + t)

    def imm16(s, r, v):
        s.clob()
        w = v - 0x10000 if v >= 0x8000 else v
        if -128 <= w <= 127:
            s.e('moveq\t#%d,%%%s' % (w, r))
        else:
            s.e('move.w\t#%d,%%%s' % (w, r))

    def region(s, v):
        return 'W' if s.window(v) and s.i.b != s.main else 'R'

    def zaddr(s, r):
        """d7.w := Z80 address held in IX/IY."""
        s.clob(x=True)
        s.e('move.l\t%%%s,%%d7' % IDX[r])
        s.e('sub.l\t%a5,%d7')

    # -------------------------------------------------------------- one instruction
    def same_block(s, i, n):
        r = []
        while len(r) < n and i.next and i.next not in s.blocks and i.next not in s.ov:
            i = s.p.ins[i.next]
            r.append(i)
        return r

    def ld(s, i):
        """Loads; returns the number of extra instructions merged."""
        d, x = i.args
        nx = s.same_block(i, 1)
        # both halves of a pair, one after the other
        if d in PAIR and nx and nx[0].op == 'ld' and nx[0].args[0] in PAIR and PAIR[nx[0].args[0]] == PAIR[d] and nx[0].args[0] != d:
            d2, x2 = nx[0].args
            pr = PAIR[d]
            if x2 not in (pr[0], pr[1], '(%s)' % pr) and x not in ('r',):
                h, l = (x, x2) if d in HI else (x2, x)
                r = RR[pr]
                bad = x in (pr[0], pr[1], '(%s)' % pr)
                if h in HI and l in LO and l != 'a' and PAIR[h] == PAIR[l] and not bad:
                    s.clob()
                    s.e('move.w\t%%%s,%%%s' % (HI[h], r))
                    s.reg[pr] = s.reg[PAIR[h]]
                    s.stats['pairmove'] += 1
                    return 1
                if not bad and (l in LO or l.startswith('(') or isimm(l)) and (h in LO or h.startswith('(') or isimm(h)):
                    s.live = s.lout[nx[0].k]
                    if isimm(h) and isimm(l):
                        s.imm16(r, num(h) << 8 | num(l))
                        s.reg[pr] = None
                        return 1
                    if isimm(h):
                        le = '%' + LO[l] if l in LO else s.mem(l)
                        s.clob()
                        s.e('move.w\t#%d,%%%s' % (num(h) << 8, r) if num(h) else 'moveq\t#0,%%%s' % r)
                        s.e('move.b\t%s,%%%s' % (le, r))
                    else:
                        he = '%' + LO[h] if h in LO else s.mem(h, 'a0')
                        le = '%' + LO[l] if l in LO else '#%d' % num(l) if isimm(l) else s.mem(l, 'a1')
                        s.clob()
                        s.e('move.b\t%s,-(%%sp)' % he)
                        s.e('move.w\t(%%sp)+,%%%s' % r)
                        s.e('move.b\t%s,%%%s' % (le, r))
                    s.reg[pr] = None
                    s.stats['pairload'] += 1
                    return 1
        if d in RR or d in IDX or d == 'sp':
            if x.startswith('('):
                v = s.p.value(i, x[1:-1])
                s.clob()
                r = '%' + RR[d] if d in RR else '%d7'
                s.e('move.b\t%s,-(%%sp)' % s.abs(v + 1))
                s.e('move.w\t(%%sp)+,%s' % r)
                s.e('move.b\t%s,%s' % (s.abs(v), r))
                if d in IDX:
                    s.e('lea\t(%%a5,%%d7.w),%%%s' % IDX[d])
                else:
                    s.reg[d] = None
                return 0
            v = s.p.value(i, x)
            if v is None:
                raise Error(i.text)
            if d in IDX:
                s.e('lea\t%d(%%a5),%%%s' % (v - 0x10000 if v >= 0x8000 else v, IDX[d]))
            elif d == 'sp':
                s.e('move.l\tz_sp0(%a6),%sp')
            else:
                s.imm16(RR[d], v)
                s.reg[d] = s.region(v)
            return 0
        if x in RR or x in IDX:
            v = s.p.value(i, d[1:-1])
            if x in IDX:
                s.zaddr(x)
                r = '%d7'
            else:
                r = '%' + RR[x]
            s.clob()
            s.e('move.b\t%s,%s' % (r, s.abs(v)))
            s.e('move.w\t%s,-(%%sp)' % r)
            s.e('move.b\t(%%sp)+,%s' % s.abs(v + 1))
            return 0
        if x == 'r':
            s.clob(x=True)
            s.e('jbsr\tz_rnd')
            s.externs.add('z_rnd')
            s.setf('ZS')
            return 0
        if d.startswith('('):
            v = s.p.value(i, d[1:-1])
            if v is not None and v < 0xC000:
                if not 0x6000 <= v < 0x8000 or x != 'a':
                    raise Error('write to ROM ' + i.text)
                s.clob(x=True)
                s.e('jbsr\tz_setbank')
                s.externs.add('z_setbank')
                return 0
            ea = s.mem(d)
            s.clob()
            if x in HI:
                s.e('move.w\t%%%s,-(%%sp)' % HI[x])
                s.e('move.b\t(%%sp)+,%s' % ea)
            else:
                s.e('move.b\t%s,%s' % ('%' + LO[x] if x in LO else '#%d' % num(x), ea))
                if x == 'a':
                    s.azs = True
            return 0
        # register destination
        if d == x:
            return 0
        if isimm(x):
            v = num(x)
            s.clob()
            if d in HI:
                s.e('andi.w\t#255,%%%s' % HI[d])
                if v:
                    s.e('ori.w\t#%d,%%%s' % ((v << 8) - (0x10000 if v > 127 else 0), HI[d]))
            elif d == 'a':
                s.e('moveq\t#%d,%%d0' % (v - 256 if v > 127 else v))
            else:
                s.e('move.b\t#%d,%%%s' % (v, LO[d]))
        elif x in HI:
            s.clob()
            s.e('move.w\t%%%s,-(%%sp)' % HI[x])
            if d in LO:
                s.e('move.b\t(%%sp)+,%%%s' % LO[d])
            else:
                s.e('move.w\t(%sp)+,%d7')
                s.e('move.b\t%%%s,%%d7' % HI[d])
                s.e('move.w\t%%d7,%%%s' % HI[d])
        else:
            s.wr(d, '%' + LO[x] if x in LO else s.mem(x))
        if d in PAIR:
            s.reg[PAIR[d]] = None
        if d == 'a':
            s.azs = True
        return 0

    def alu(s, i):
        o = i.op
        a = i.args
        x = a[-1]
        if len(a) == 2 and a[0] in RR:
            r, q = '%' + RR[a[0]], '%' + RR[x]
            if o == 'add':
                s.clob(x=True)
                s.e('add.w\t%s,%s' % (q, r))
                s.setf('C', True)
            else:
                m = {'adc': 'addx.w', 'sbc': 'subx.w'}[o]
                if o == 'sbc' and s.c0:
                    s.clob(x=True)
                    s.e('sub.w\t%s,%s' % (q, r))
                else:
                    s.carry_x(bool(s.live & {'Z'}))
                    s.e('%s\t%s,%s' % (m, q, r))
                s.setf('CZS', True)
            s.reg[a[0]] = None
            return
        if len(a) == 2 and a[0] in IDX:
            c = 'C' in s.live
            if c:
                s.zaddr(a[0])
            s.e('lea\t(%%%s,%%%s.w),%%%s' % (IDX[a[0]], RR[x], IDX[a[0]]))
            if c:
                s.e('add.w\t%%%s,%%d7' % RR[x])
                s.setf('C', True)
            else:
                s.loc['C'] = {'d6'}
            return
        if x == 'a' and o in ('sub', 'xor'):
            s.clob()
            s.e('moveq\t#0,%d0')
            s.setf('CZS')
            s.azs = True
            return
        if x == 'a' and o in ('and', 'or'):
            if not s.azs:
                s.clob()
                s.e('tst.b\t%d0')
            else:
                s.stats['tst elided'] += 1
            s.setf('CZS')
            s.azs = True
            return
        if o in ('adc', 'sbc'):
            src = s.rd(x, dn=True)
            s.carry_x(bool(s.live & {'Z'}))
            s.e('%s.b\t%s,%%d0' % ({'adc': 'addx', 'sbc': 'subx'}[o], src))
            s.setf('CZS', True)
            return
        src = s.rd(x, dn=(o == 'xor' and x.startswith('(')))
        s.clob(x=o in ('add', 'sub'))
        v = num(x)
        if o in ('add', 'sub') and v is not None and 1 <= v <= 8:
            m = o + 'q.b'
        else:
            m = {'add': 'add.b', 'sub': 'sub.b', 'and': 'and.b', 'or': 'or.b', 'xor': 'eor.b', 'cp': 'cmp.b'}[o]
        s.e('%s\t%s,%%d0' % (m, src))
        s.setf('CZS', o in ('add', 'sub'))
        s.azs = o in ('and', 'or', 'xor')

    def shift(s, i, n):
        """cb-prefixed shifts and rotates on any operand."""
        o, t = i.op, i.args[0]
        m = {'rlc': 'rol', 'rrc': 'ror', 'rl': 'roxl', 'rr': 'roxr', 'sla': 'lsl', 'sra': 'asr', 'srl': 'lsr'}[o]
        isx = m not in ('rol', 'ror')
        if t in LO:
            if o in ('rl', 'rr'):
                s.carry_x()
            s.clob(x=isx)
            s.e('%s.b\t#%d,%%%s' % (m, n, LO[t]))
            s.setf('CZS', isx)
        else:
            if t in HI:
                src = s.rd(t)
                ea = None
            else:
                ea = s.mem(t)
                s.clob()
                s.e('move.b\t%s,%%d5' % ea)
            if o in ('rl', 'rr'):
                s.carry_x()
            s.clob(x=isx)
            s.e('%s.b\t#%d,%%d5' % (m, n))
            if s.live:
                s.e('move.w\t%sr,%d6')
            if ea:
                s.e('move.b\t%%d5,%s' % ea)
            else:
                s.wr(t, '%d5')
            for f in 'CZS':
                s.loc[f] = {'d6'}
        if t in PAIR:
            s.reg[PAIR[t]] = None

    def incdec(s, i):
        o, t = i.op, i.args[0]
        q = {'inc': 'addq', 'dec': 'subq'}[o]
        if t in RR:
            s.clob(x=True)
            s.e('%s.w\t#1,%%%s' % (q, RR[t]))
        elif t in IDX:
            s.e('%s.l\t#1,%%%s' % (q, IDX[t]))
        elif t in HI:
            s.clob(x=True)
            s.e('%s.w\t#256,%%%s' % ({'inc': 'add', 'dec': 'sub'}[o], HI[t]))
            if s.live & {'Z', 'S'}:
                s.e('move.w\t%%%s,-(%%sp)' % HI[t])
                s.e('move.b\t(%sp)+,%d5')
            s.setf('ZS')
            s.reg[PAIR[t]] = None
        else:
            ea = '%' + LO[t] if t in LO else s.mem(t)
            s.clob(x=True)
            s.e('%s.b\t#1,%s' % (q, ea))
            s.setf('ZS')
            if t in PAIR:
                s.reg[PAIR[t]] = None

    def bitop(s, i):
        n, t = int(i.args[0]), i.args[1]
        m = {'bit': 'btst', 'set': 'bset', 'res': 'bclr'}[i.op]
        if t in LO or t in HI:
            r, k = ('%' + LO[t], n) if t in LO else ('%' + HI[t], n + 8)
            s.clob('Z')
            s.e('%s\t#%d,%s' % (m, k, r))
        else:
            ea = s.mem(t)
            s.clob('Z')
            s.e('%s\t#%d,%s' % (m, n, ea))
        if i.op == 'bit':
            if 'S' in s.live:           # undefined on the Z80 too; only conservative liveness gets here
                s.stats['sign after bit'] += 1
            s.setf('Z')
            s.loc['S'] = {'d6'}
        elif t in PAIR:
            s.reg[PAIR[t]] = None

    def cond(s, c):
        """Branch condition suffix for a Z80 condition, testing d6 if needed."""
        f, v = COND[c]
        if 'ccr' in s.loc[f]:
            s.stats['cond in ccr'] += 1
            return CC[f, v]
        s.stats['cond in d6'] += 1
        # the other CCR flags survive, Z does not
        for g in 'Z':
            s.loc[g].discard('ccr')
        s.e('btst\t#%d,%%d6' % BIT[f])
        return 'ne' if v else 'eq'

    def goto(s, t, cc=None):
        i = s.i
        op = 'j' + cc if cc else 'jra'
        if t[0] == 'bios':
            n = 'bios_%04x' % t[1]
            s.externs.add(n)
        elif t[0] == 'dyn':
            raise Error('dynamic jump ' + i.text)
        elif t[0] == 'ram':
            n = 'z_ram_%04x' % t[1]
            s.externs.add(n)
        else:
            if t not in s.p.ins:
                raise Error('%s: no code at %02x:%04x' % (i.text, *t))
            n = s.label(t)
        s.e('%s\t%s' % (op, n))

    def jsr(s, t):
        if t[0] == 'bios':
            n = 'bios_%04x' % t[1]
            s.externs.add(n)
        elif t[0] == 'dyn':
            s.dyncalls.add(t[1])
            s.e('move.l\tz_vec(%a6),%a0')
            s.e('move.l\t%d(%%a0),%%a0' % ((t[1] - 0x8000) * 4))
            s.e('jsr\t(%a0)')
            return
        else:
            if t not in s.p.ins:
                raise Error('no code at %02x:%04x' % t)
            n = s.label(t)
        s.e('jbsr\t' + n)

    def one(s, i):
        o, a = i.op, i.args
        skip = 0
        if o == 'ld':
            skip = s.ld(i)
        elif o in ('add', 'adc') and s.same_block(i, 1) and s.same_block(i, 1)[0].op == 'daa':
            d = s.same_block(i, 1)[0]
            s.live = s.lout[d.k]
            s.df = ALL
            if s.live - {'C'}:
                raise Error('zero/sign after daa')
            src = s.rd(a[-1], dn=True)
            if o == 'adc':
                s.carry_x()
            s.clob(x=True)
            if o == 'add':
                s.e('move.w\t#0,%ccr')
            s.e('abcd\t%s,%%d0' % src)
            s.setf('CZS', True)
            skip = 1
        elif o in ('add', 'adc', 'sub', 'sbc', 'and', 'or', 'xor', 'cp'):
            nx = s.same_block(i, 7) if a == ['a', 'a'] and o == 'add' else []
            n = 1
            while n <= len(nx) and nx[n - 1].text == i.text:
                n += 1
            if n > 1:
                s.live = s.lout[nx[n - 2].k]
                s.clob(x=True)
                s.e('lsl.b\t#%d,%%d0' % n)
                s.setf('CZS', True)
                skip = n - 1
            else:
                s.alu(i)
        elif o in ('inc', 'dec'):
            s.incdec(i)
        elif o in ('bit', 'set', 'res'):
            s.bitop(i)
        elif o in ('rlca', 'rrca', 'rla', 'rra') or o in ('srl', 'sla'):
            n = 1
            if o not in ('rla', 'rra'):
                nx = s.same_block(i, 7)
                while n <= len(nx) and nx[n - 1].text == i.text:
                    n += 1
                if n > 1:
                    s.live = s.lout[nx[n - 2].k]
            skip = n - 1
            if o in ('srl', 'sla'):
                s.shift(i, n)
            else:
                m = {'rlca': 'rol', 'rrca': 'ror', 'rla': 'roxl', 'rra': 'roxr'}[o]
                x = o in ('rla', 'rra')
                if x:
                    s.carry_x()
                s.clob(x=x)
                s.e('%s.b\t#%d,%%d0' % (m, n))
                s.setf('C', x)
        elif o in ('rlc', 'rrc', 'rl', 'rr', 'sra'):
            s.shift(i, 1)
        elif o == 'neg':
            s.clob(x=True)
            s.e('neg.b\t%d0')
            s.setf('CZS', True)
        elif o == 'cpl':
            s.clob()
            s.e('not.b\t%d0')
        elif o == 'scf':
            s.clob(x=True)
            s.e('move.w\t#17,%ccr')
            s.setf('C', True)
        elif o == 'ccf':
            if 'd6' not in s.loc['C']:
                s.spill()
            s.clob()
            s.e('eori.b\t#1,%d6')
            s.loc['C'] = {'d6'}
        elif o == 'ex':
            if a[0] == 'de':
                s.e('exg\t%d2,%d3')
                s.reg['de'], s.reg['hl'] = s.reg['hl'], s.reg['de']
            elif a[0] == 'af':
                s.spill()
                s.e('jbsr\tz_exaf')
                s.externs.add('z_exaf')
                s.reset_flags()
            else:
                raise Error('needs an override: ' + i.text)
        elif o == 'exx':
            s.clob(x=True)
            s.e('jbsr\tz_exx')
            s.externs.add('z_exx')
            s.reg = dict.fromkeys(s.reg)
        elif o == 'ldir':
            s.clob(x=True)
            s.e('jbsr\tz_ldir')
            s.externs.add('z_ldir')
        elif o == 'push':
            r = a[0]
            if r == 'af':
                s.spill()
                s.clob()
                s.e('move.w\t%d6,-(%sp)')
                s.e('move.b\t%d0,(%sp)')
            elif r in IDX:
                s.zaddr(r)
                s.e('move.w\t%d7,-(%sp)')
            else:
                s.clob()
                s.e('move.w\t%%%s,-(%%sp)' % RR[r])
        elif o == 'pop':
            r = a[0]
            if i.k in s.pops:
                s.e('addq.l\t#4,%sp\t| drops a return address')
                if r == 'af':
                    s.reset_flags()
                s.stats['return addresses dropped'] += 1
            elif r == 'af':
                s.clob()
                s.e('move.b\t(%sp),%d0')
                s.e('move.w\t(%sp)+,%d6')
                s.reset_flags()
            elif r in IDX:
                s.e('move.w\t(%sp)+,%a0')
                s.e('lea\t(%%a5,%%a0.w),%%%s' % IDX[r])
            else:
                s.clob()
                s.e('move.w\t(%%sp)+,%%%s' % RR[r])
                s.reg[r] = None
        elif o in ('di', 'ei'):
            s.e('Z_' + o.upper())
        elif o in ('nop', 'im'):
            pass
        elif o == 'out':
            src = s.rd(a[1])
            s.clob(x=True)
            s.e('move.b\t%s,%%d5' % src)
            s.e('jbsr\tz_out')
            s.externs.add('z_out')
        elif o == 'outi':
            s.clob(x=True)
            s.e('jbsr\tz_outi')
            s.externs.add('z_outi')
            if 'Z' in s.live:
                s.e('move.w\t%d1,-(%sp)')
                s.e('move.b\t(%sp)+,%d5')
            s.setf('ZS')
        elif o == 'in':
            s.clob(x=True)
            s.e('jbsr\tz_in')
            s.externs.add('z_in')
            s.wr(a[0], '%d5')
            if s.live & {'Z', 'S'}:
                s.e('tst.b\t%d5')
            s.setf('ZS')
        elif o == 'djnz':
            s.spill(s.live, s.use)
            s.clob(x=True)
            s.e('sub.w\t#256,%d1')
            s.e('cmp.w\t#256,%d1')
            s.goto(s.kind[i.k][1], 'cc')
            s.reg['bc'] = None
        elif o in ('jp', 'jr'):
            if s.kind[i.k][0] == 'dynjump':
                raise Error('needs an override: ' + i.text)
            s.spill(s.live, s.use)
            s.goto(s.kind[i.k][1], s.cond(a[0]) if len(a) == 2 else None)
        elif o == 'call':
            s.spill(s.live, s.use)
            if len(a) == 2:
                c = s.cond(a[0])
                s.e('b%s.s\t1f' % INV[c])
                s.jsr(s.kind[i.k][1])
                s.out.append('1:')
            else:
                s.jsr(s.kind[i.k][1])
            s.reset()
        elif o == 'ret':
            s.spill(s.live, s.use)
            if a:
                c = s.cond(a[0])
                s.e('b%s.s\t1f' % INV[c])
                s.e('rts')
                s.out.append('1:')
            else:
                s.e('rts')
        else:
            raise Error('unknown instruction ' + i.text)
        # carry known clear? (lets sbc hl,rr become a plain sub)
        s.c0 = o in ('and', 'or', 'xor') or o == 'sub' and a == ['a'] or s.c0 and not (flag_def(i) & {'C'}) and o not in ('call',)
        return skip

    def reset_flags(s):
        for f in 'CZS':
            s.loc[f] = {'d6'}
        s.azs = False

    # -------------------------------------------------------------- whole program
    def run(s):
        s.cfg()
        s.popret()
        s.liveness()
        s.errors = []
        s.reset()
        s.c0 = False
        order = s.p.order
        n = 0
        prev = None
        until = None
        while n < len(order):
            k = order[n]
            i = s.p.ins[k]
            if until and k[0] == until[0] and k[1] < until[1]:
                n += 1
                continue
            until = None
            if k in s.blocks or k in s.p.names or prev is None or s.p.ins[prev].next != k:
                if k in s.blocks or prev is None or s.p.ins[prev].next != k:
                    if prev and s.p.ins[prev].next == k and s.succ[prev] and k in s.succ[prev] and prev not in s.ov:
                        s.i = s.p.ins[prev]
                        s.live, s.use, s.df = s.lin[k], NONE, NONE
                        s.spill(s.lin[k])
                    s.reset()
                    s.c0 = False
                s.out.append('%s:' % s.label(k))
            s.out.append('| %04x %s' % (i.a, i.text))
            if k in s.ov:
                ov = s.ov[k]
                s.reset()
                for l in ov.code:
                    s.out.append(l)
                s.externs.update(ov.externs)
                s.reset()
                s.c0 = False
                s.stats['overridden'] += 1
                until = (k[0], ov.end) if ov.end else None
                prev = k
                n += 1
                continue
            s.begin(i)
            try:
                skip = s.one(i)
            except Error as x:
                s.errors.append('%02x:%04x %s' % (*k, x))
                skip = 0
            s.stats['translated'] += 1 + skip
            for j in range(skip):
                n += 1
                s.out.append('| %04x %s' % (order[n][1], s.p.ins[order[n]].text))
            prev = order[n]
            n += 1
        return s.out


class Override:
    """Hand-written replacement for the code from its key up to (not including) end."""

    def __init__(s, code, end=None, succ=(), calls=(), ret=None, use=ALL, defs=NONE, externs=(), push=0):
        s.code = ['\t' + l if not l.endswith(':') and not l.startswith('|') else l for l in code]
        s.end, s.succ, s.calls, s.ret, s.use, s.defs, s.externs = end, list(succ), list(calls), ret, use, defs, externs
        s.push = push                   # words left on the stack for the first successor
