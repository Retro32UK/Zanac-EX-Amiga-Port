#!/usr/bin/env python3
"""The AGA side alone, for a long time and with real timing: blits that take time, interrupts in the middle of the work, guarded memory.
   soak.py area frames seed mode cpu [bhell]      cpu: how many times faster than 7 MHz (2 = A1200, 8 = 030, 20 = 060)"""
import ctypes, os, random, struct, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = os.path.join(R, 'build'); E = os.environ.get('ELF', B)
area, N, seed, mode, cpu = map(int, sys.argv[1:6]); bh = int((sys.argv + [0] * 7)[6]); syms = {}
for l in subprocess.check_output(['m68k-linux-gnu-nm', E + '/am0.elf'], text=True).splitlines():
    v = l.split()
    if len(v) == 3: syms[v[2]] = int(v[0], 16)
l = ctypes.CDLL(B + '/soak.so'); g = lambda t, n: t.in_dll(l, n); base = 0xC01000
ctypes.memmove(g(ctypes.c_ubyte * 0x20000, 'rom'), open(R + '/zanacex.rom', 'rb').read(), 0x20000)
im = bytearray(open(E + '/am0.elf.raw', 'rb').read()); im1 = open(E + '/am1.elf.raw', 'rb').read(); i = 0
while i < len(im) - 3:
    if im[i:i + 2] != im1[i:i + 2]: im[i:i + 4] = struct.pack('>I', struct.unpack('>I', im[i:i + 4])[0] + base & 0xffffffff); i += 4
    else: i += 2
slow = g(ctypes.c_ubyte * 0x80000, 'slow'); at = lambda n: ctypes.addressof(slow) + base - 0xC00000 + syms[n]
ctypes.memmove(ctypes.addressof(slow) + base - 0xC00000, bytes(im), len(im))
for n, s in (('s_rnd', 'z_rnd'), ('s_wait', 'b07_4b2a_espera1'), ('s_unreach', 'z_unreach'), ('s_irq6', 'irq6')): g(ctypes.c_uint32, n).value = base + syms[s]
g(ctypes.c_uint32, 's_zz').value = base + syms['zone'] + 0x8000
AGA = 0x90000 + 8 * random.Random(seed).randrange(8192)       # it may lie anywhere
import re; asize = struct.unpack('>I', open(E + '/aga.bin', 'rb').read()[60:64])[0] + int(re.search(r'#define AROOM (\d+)', open(R + '/amiga/aga.c').read()).group(1)) + 7 & ~7
d = open(E + '/aga.bin', 'rb').read(); g(ctypes.c_int, 'is_aga').value = 1; g(ctypes.c_uint32, 'aga_at').value = AGA; g(ctypes.c_uint32, 'fast_at').value = 0x400000
ctypes.memmove(ctypes.addressof(g(ctypes.c_ubyte * 0x200000, 'chip')) + AGA, d, len(d))
ctypes.memmove(at('crack'), b'\0', 1); l.start_amiga(ctypes.c_uint32(seed * 7919 + 1), base + syms['_start'], 0x10000)
U = lambda n, v: setattr(g(ctypes.c_uint32, n), 'value', v); ram = (ctypes.c_ubyte * 0x4000).from_address(ctypes.cast(g(ctypes.c_void_p, 'amy_ram'), ctypes.c_void_p).value)
g(ctypes.c_long, 'word_t').value = 0; poke = lambda n, v: ctypes.memmove(at(n), bytes([v]), 1); peek = lambda n: ctypes.string_at(at(n), 1)[0]
rng = random.Random(seed); first = None; joy = 0; warps = 0; areas = {}; weps = set(); lates = 0; hang = 0; r = l.soak_frame(0)
U('s_crash', base + syms.get('crash', 0)); U('lo_code', base); U('hi_code', base + syms['ctx']); U('hi_text', base + int(os.environ.get('TEXT', '0'), 0)); U('lo_data', base); U('hi_data', base + syms['_end']); U('lo_stack', base + syms['rseed'] + 2); U('hi_stack', base + syms['stack']); U('hi_chip', AGA + asize); U('end_chip', 0x10000 + int(os.environ.get('CHIP') or open(E + '/chip2.size').read()))
g(ctypes.c_long, 'word_t').value = 4 * cpu; g(ctypes.c_long, 'frame_t').value = 141875 * cpu
god = not os.environ.get('MORTAL'); idle = os.environ.get('IDLE'); still = 0; was = None        # IDLE: left alone with the program's own invincibility; says so when the game stands still
for f in range(1, N):
    if r: break
    if f == 2: poke('amode', rng.choice([0, 1])); poke('gmode', mode); poke('bhell', bh)
    if f == 3 and idle: poke('god', 1)
    alive = ram[0x400] == 0x81 and not ram[0x10] & 0x80
    if f % 8 == 0: joy = (rng.choice([0, 1, 2, 4, 8, 5, 9, 6, 10]) | (0x30 if f & 8 else 0)) if alive else (0x30 if f & 8 else 0)
    if idle and alive: joy = 0x30 if still > 60 and f & 8 else 0      # fire: past the page of the best times
    if idle == 'weapons' and alive and first and f % 700 == 100: ram[0x720:0x740] = (0x53, ram[0x401], ram[0x402], 0, 0, 1) + (0,) * 16 + (rng.randrange(8),) + (0,) * 9
    if first is None and area > 1: ram[0x4f], ram[0x43] = 1, area
    if alive:
        if first is None: first = f
        if f % 64 == 0: ram[0x12] = 3
        if god and not idle: ram[0x405] |= 0x80; ram[0x416] = 0x40
        if f % 500 == 100 and not idle: ram[0x720:0x740] = (0x53, ram[0x401], ram[0x402], 0, 0, 1) + (0,) * 16 + (rng.randrange(8),) + (0,) * 9
        if os.environ.get('F2') and f % 700 == 0: poke('gmode', rng.randrange(4))
    if idle:
        now = bytes(ram[0x400:0x7a0]) + bytes(ram[0xc4:0xc6]); still = still + 1 if now == was else 0; was = now
        if still == 400:
            print('stands still since frame', f - 400, 'area', ram[0x81], 'pause', hex(ram[0x1a]), 'state', hex(ram[0x10]), 'base', ram[0xc0], 'time', ram[0xc4], 'wait', ram[0x21], 'god', peek('god'))
            l.m68k_get_reg.restype = ctypes.c_uint32; names = sorted((v, k) for k, v in syms.items() if v < syms['ctx']); import bisect
            def where(a): i = bisect.bisect(names, (a - base, '~')) - 1; return '%s+%x' % (names[i][1], a - base - names[i][0])
            sp = l.m68k_get_reg(None, 15); print('pc', where(l.m68k_get_reg(None, 16)), 'sp', hex(sp)); top = base + syms['stack']
            for a in range(sp, top - 2, 2):
                v = struct.unpack('>I', bytes(slow[a - 0xC00000:a - 0xC00000 + 4]))[0]
                if base < v < base + syms['ctx'] and not v & 1: print('  ', hex(a), where(v))
            print('objects'); [print('  %02x' % k, bytes(ram[0x400 + 32 * k:0x420 + 32 * k]).hex()) for k in range(26) if ram[0x400 + 32 * k]]; print('c080', bytes(ram[0x80:0x100]).hex()); print('voices', [bytes(ram[0x10c + 32 * k:0x12c + 32 * k]).hex() for k in range(6)]); break
    r = l.soak_frame(joy); lates += peek('late'); hang = max(hang, struct.unpack('>H', ctypes.string_at(at('stuck'), 2))[0]); areas[ram[0x81]] = areas.get(ram[0x81], 0) + 1; weps.add(ram[0x3c])
print('area %d seed %d mode %d cpu %d bh %d: %s after %d frames; areas %s weapons %s; stack used %d; late %d, longest wait %d' % (area, seed, mode, cpu, bh, 'FAULT ' + g(ctypes.c_char * 4000, 'msg').value.decode() if r else 'fine', f, areas, sorted(weps), base + syms['stack'] - g(ctypes.c_uint32, 'min_sp').value, lates, hang), flush=True)
if os.environ.get('SYM'):
    rd = lambda n, k: struct.unpack('>%dI' % k, ctypes.string_at(at(n), 4 * k))
    for n, k in (('aback', 1), ('aground', 1), ('abob', 1), ('al', 2), ('part', 1), ('pold', 2), ('abuf', 2)): print(n, [hex(x - AGA) for x in rd(n, k)])
    print('allocated', hex(asize))
