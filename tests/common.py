import ctypes, os, re, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
BUILD = os.path.join(ROOT, 'build')
import translate as T
import z80to68k as Z
LISTING = os.environ.get('ZANAC_LISTING', os.path.join(ROOT, 'listing'))


def sh(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode:
        sys.exit(' '.join(a) + '\n' + (r.stdout + r.stderr)[:3000])
    return r.stdout


def program():
    return T.Program([(b, os.path.join(LISTING, 'src', 'zanacex_b%02d.asm' % b)) for b in T.BANKS])


def plain(p, i):
    """Instruction text with every label turned into a number."""
    a = []
    for x in i.args:
        q = x[1:-1] if x.startswith('(') else x
        v = None
        if not re.match(r'^(a|b|c|d|e|h|l|r|af|af\'|bc|de|hl|sp|i[xy]([+-].*)?|nz|z|nc|p|m)$', q) or q == 'c' and False:
            v = p.value(i, q)
        a.append(x if v is None or i.op in ('bit', 'set', 'res', 'im') else x.replace(q, '0%xh' % v))
    return (i.op + ' ' + ','.join(a)).strip()


def z80asm(lines, tag):
    """lines: (address, text) in rising order -> (first address, bytes)."""
    src, prev = [], None
    for a, t in lines:
        src.append('\torg 0%xh\n\t%s' % (a, t) if a != prev else '\t' + t)
        prev = None
    f = os.path.join(BUILD, tag)
    open(f + '.z80', 'w').write('\n'.join(src) + '\n')
    sh('pasmo', f + '.z80', f + '.bin')
    return lines[0][0], open(f + '.bin', 'rb').read()


def link(name, *objs):
    o = []
    for x in objs:
        out = os.path.join(BUILD, name + '_' + os.path.basename(x)[:-2] + '.o')
        sh('m68k-linux-gnu-as', '-m68000', '-I', os.path.join(ROOT, 'runtime'), '-o', out, x)
        o.append(out)
    elf, raw = os.path.join(BUILD, name + '.elf'), os.path.join(BUILD, name + '.raw')
    sh('m68k-linux-gnu-ld', '-Ttext', '0x10000', '-o', elf, *o)
    sh('m68k-linux-gnu-objcopy', '-O', 'binary', elf, raw)
    syms = {}
    for l in sh('m68k-linux-gnu-nm', elf).splitlines():
        v = l.split()
        if len(v) == 3:
            syms[v[2]] = int(v[0], 16)
    return open(raw, 'rb').read(), syms


class Harness:
    def __init__(s, code, syms, main_bank=6):
        s.l = ctypes.CDLL(os.path.join(BUILD, 'harness.so'))
        s.l.setup()
        low = (ctypes.c_ubyte * 0x40000).in_dll(s.l, 'low')
        assert len(code) < 0x30000
        ctypes.memmove(ctypes.addressof(low) + 0x10000, code, len(code))
        ctypes.c_uint32.in_dll(s.l, 'a_done').value = syms['t_done']
        ctypes.c_uint32.in_dll(s.l, 'a_vec').value = syms.get('z_vectors', 0)
        ctypes.c_int.in_dll(s.l, 'main_bank').value = main_bank
        s.rom = ((ctypes.c_ubyte * 0x4000) * 8).in_dll(s.l, 'rom')
        s.syms = syms
        s.l.many.restype = ctypes.c_uint32
        s.l.many.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int, ctypes.c_int, ctypes.c_long, ctypes.c_void_p]

    def load(s, bank, off, data):
        ctypes.memmove(ctypes.addressof(s.rom[bank]) + off, data, len(data))

    def run(s, bank, za, ma, first, n, mode, budget=20000):
        c = (ctypes.c_int * 4)()
        r = s.l.many(bank, za, ma, first, n, mode, budget, c)
        return list(c), (None if r == 0xffffffff else r)

    @property
    def msg(s):
        return ctypes.create_string_buffer(4000) and (ctypes.c_char * 4000).in_dll(s.l, 'msg').value.decode()

    def cycles(s):
        return (ctypes.c_uint64.in_dll(s.l, 'tot_z').value, ctypes.c_uint64.in_dll(s.l, 'tot_m').value)
