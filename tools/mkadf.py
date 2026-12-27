#!/usr/bin/env python3
"""Builds build/zanac.adf from zanacex.rom and the translated code."""
import re, os, struct, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(R)
def sh(c):
    if subprocess.call(c, shell=True): sys.exit('failed: ' + c)
P = 'm68k-linux-gnu-'
rom = open('zanacex.rom', 'rb').read()
import hashlib
if hashlib.sha1(rom).hexdigest() != '23e702084e3031158a50a0560746767bbc1b7bee': sys.exit('zanacex.rom is not the expected version')
b = [rom[i * 0x4000:(i + 1) * 0x4000] for i in range(8)]
os.makedirs('build', exist_ok=True)
open('build/banks.bin', 'wb').write(b''.join(b[:5]) + b[6] + b[7])
sh('python3 tools/mkintro.py')
sh('python3 tools/mkgfx.py')
sh('python3 tools/font8.py'); sh('python3 tools/mkcrack.py'); sh('python3 tools/mktape.py')
sh('python3 tools/mkslop.py')
sh('gcc -O2 -Itests/third_party/z80 tools/tunedump.c tests/third_party/z80/z80.c -o build/tunedump')
sh('python3 tools/mkmusic.py')
sh('python3 tools/mksfx.py')
sh('python3 tools/mkaga.py')
q = open('build/samples.bin', 'rb').read(); n = len(q) - 4 * struct.unpack('>H', q[2:4])[0]; open('build/samples.head', 'wb').write(q[:n]); sampledata = q[n:] + open('build/sfx.bin', 'rb').read()       # the sounds go straight to chip memory
sh('python3 tools/translate.py listing build/zanac_amiga.s amiga > build/translate.log')
# the third weapon runs round the ship in 16 frames, 20 pixels at a time. With Amiga graphics: 32 steps half as long
s0 = open('build/zanac_amiga.s').read(); i = s0.index('\nb06_8eb3_arma3_sigue:'); j = s0.index('\n| 8f14', i); w = s0[i:j]
for a, b in (('\taddq.b\t#1,18(%a2)\n', '\tjbsr\tz_drone\n'), ('\tmove.b\t8(%a2),%d3\n', '\tmove.b\t8(%a2),%d3\n\tjbsr\tz_half\n'), ('\tmove.b\t10(%a2),%d3\n', '\tmove.b\t10(%a2),%d3\n\tjbsr\tz_half\n')): assert w.count(a) == 1, a; w = w.replace(a, b)
s0 = s0[:i] + w + s0[j:]
# a fault of the original: the friendly craft is moved by a jump and not by a call, so when it leaves the screen one address too many comes off the stack and the game runs wild
a = '| a915 jp nz,mueve_y_pinta\n\tjne\tb06_8449_mueve_y_pinta\n'; assert s0.count(a) == 1; s0 = s0.replace(a, '| a915 jp nz,mueve_y_pinta: called instead\n\tbeq.s\t9f\n\tjbsr\tb06_8449_mueve_y_pinta\n\trts\n9:\n')
if 'WEB' in sys.argv:       # the game waits for the next picture asleep
    a = '\nb07_4b2a_espera1:\n'; assert s0.count(a) == 1
    s0 = s0.replace(a, a + "1:\tbset\t#5,-0x0c20(%a5)\n\tmove\t#0x2700,%sr\n\ttst.b\t-0x3fdf(%a5)\n\tbne.s\t2f\n\tstop\t#0x2000\n\tbra.s\t1b\n2:\tmove\t#0x2000,%sr\n")
open('build/zanac_amiga.s', 'w').write('\t.globl\tz_drone,z_half\n' + s0)
# The program is for the 68000. What only runs on AGA machines is compiled for the 68020 as well and takes the place of the first; what
# both use is there twice, the second under the name xxx__20. Both come from the same source, so they share all their variables.
for cpu in ('68000', '68020'):
    sh(P + 'gcc -m%s -mstrict-align -fno-store-merging -O2 -fno-inline-small-functions -fomit-frame-pointer -ffreestanding -fno-builtin %s %s -Wall -Wno-misleading-indentation -Wno-parentheses -S amiga/native.c -o build/native%s.s' % (cpu, '-fno-ipa-sra -fno-ipa-cp -fno-ipa-ra -fno-partial-inlining' if cpu == '68020' else '', ' '.join('-D' + a for a in sys.argv[1:]), cpu))
def functions(p): s = open(p).read(); return s, {m.group(1): m.group(0) for m in re.finditer(r'\t\.type\t([\w.]+), @function\n\1:\n.*?\t\.size\t\1, \.-\1\n', s, re.S)}
(s0, f0), (_, f2) = functions('build/native68000.s'), functions('build/native68020.s')
src = open('amiga/aga.c').read(); own = {n for n in f2 if re.search(r'^\w[^;=\n]*\b' + n + r'\(', src, re.M)}
plain = {'burst', 'prand', 'gstat', 'gtime', 'alivep', 'pline', 'psave'}; own -= plain           # these run on every machine
guarded = {'aset', 'qdrain', 'qnext', 'arender', 'afmode', 'aplace', 'ashake', 'agatitle', 'aga_init', 'shine'}       # called only if ashow, qon, gmode >= 2 or aga says so
s0 = re.sub(r'\t\.type\t([\w.]+), @function\n\1:\n.*?\t\.size\t\1, \.-\1\n', lambda m: '' if m.group(1).split('.')[0] in own and m.group(1) not in own else m.group(0), s0, flags=re.S)
for n in f0:
    if n.split('.')[0] not in own: assert not (set(re.findall(r'[\w.]+', f0[n])) & own) - guarded, 'the 68000 may get into 68020 code: ' + n
both = {'hell'}; todo = list(own | both); seen = set()       # hell: called by either name, see amiga/glue.s
while todo:
    n = todo.pop()
    if n not in seen: seen.add(n); todo += [x for x in re.findall(r'[\w.]+', f2[n]) if x in f2]
both = seen - own; more = ''
LC = lambda s: re.findall(r'(\.LC\d+):\n(.*(?:\n\t\.(?:string|ascii|long|word|byte).*)*)', s)
assert LC(s0) == LC(open('build/native68020.s').read())        # the constants without a name are shared too
for n in sorted(seen):
    b = re.sub(r'\.L(?=\d)', '.M', f2[n])
    b = re.sub(r'(?<![\w.])(' + '|'.join(sorted(both, key=len, reverse=True)) + r')(?![\w.])', r'\1__20', b) if both else b
    b = '\t.chip 68020\n\t.balign 4\n' + b + '\t.chip 68000\n'
    if n in own and n in f0: s0 = s0.replace(f0[n], b)
    elif n in own: more += b
    else: more += ('\t.globl\t%s__20\n' % n) + b
open('build/am_native.s', 'w').write(s0 + '\t.text\n' + more)
sh(P + 'as -m68000 build/am_native.s -o build/am_native.o')
print('for the 68020: %d functions of its own, twice: %s' % (len(own), ' '.join(sorted(both))))
sh(P + 'gcc -m68020-60 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin -Wall -Wno-misleading-indentation -Wno-parentheses -c amiga/light.c -o build/am_light.o')
objs = []
for f in ('amiga/glue', 'runtime/runtime', 'build/zanac_amiga'):
    o = 'build/am_%s.o' % os.path.basename(f); objs.append(o)
    sh(P + 'as -m68000 %s -I runtime %s.s -o %s' % (' '.join('--defsym %s=1' % a for a in ('PROF', 'WEB') if a in sys.argv), f, o))
objs += ['build/am_native.o', 'build/am_light.o']
im = []
for base in (0, 0x01230000):
    e = 'build/am%d.elf' % len(im)
    sh('%sld --defsym=BASE=%d -z noexecstack --no-check-sections --no-warn-rwx-segments -T amiga/link.ld -o %s %s' % (P, base, e, ' '.join(objs)))
    sh('%sobjcopy -O binary -j .image %s %s.raw' % (P, e, e))
    im.append(open(e + '.raw', 'rb').read())
syms = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.check_output(P + 'nm build/am0.elf', shell=True, text=True).splitlines() if len(l.split()) == 3}
a, z = im
a += bytes(-len(a) % 4); z += bytes(-len(z) % 4)
rel, last, i = [], 0, 0
while i < len(a):
    if a[i:i + 2] != z[i:i + 2]:
        assert struct.unpack('>I', z[i:i + 4])[0] - struct.unpack('>I', a[i:i + 4])[0] & 0xffffffff == 0x01230000, hex(i)
        d = i - last
        while d >= 0xfffe: rel.append(0xfffe); d -= 0xfffe
        assert d; rel.append(d); last = i; i += 4
    else: i += 2
sh('gcc -O2 -o build/pack tools/pack.c')
def pack(d):
    open('build/pack.in', 'wb').write(d); sh('build/pack build/pack.in build/pack.out'); return open('build/pack.out', 'rb').read()
pay = pack(a); pay += bytes(len(pay) % 2); pay += struct.pack('>%dH' % (len(rel) + 1), *rel, 0) + pack(sampledata)
SND = struct.unpack('>I', open('build/sfx.head', 'rb').read(4))[0]; sfx2 = open('build/sfx2.bin', 'rb').read(); assert len(sampledata) <= SND and len(sfx2) <= SND
SMP = 0x10000 + 2 * 256 * 160 + 0x10000 + 1024 + 40 * 256 + 4100     # see init()
chip = 0x10000 + 2 * 256 * 160 + 0x10000 + 1024 + 40 * 256 + 4200 + 8 + SND + 2 * 2900 + os.path.getsize('build/gfx.bin') + 24 * 97 * 4 + 64 + 6 * 470 * 4 + 8 * 4 * 66
chip = max(chip, len(pay) + 1024) + 511 & ~511
chip2 = max(chip - SND + int(open('build/room2.h').read().split()[2]) + 511 & ~511, len(pay) + 1024 + 511 & ~511); open('build/chip.size', 'w').write(str(chip)); open('build/chip2.size', 'w').write(str(chip2))       # the second: on an AGA machine
load = len(pay) + 511 & ~511
aga = open('build/aga.bin', 'rb').read(); apack = pack(aga) + pack(sfx2); aload = len(apack) + 511 & ~511
asize = struct.unpack('>I', aga[60:64])[0] + int(re.search(r'#define AROOM (\d+)', open('amiga/aga.c').read()).group(1)) + 7 & ~7
sh('%sas -m68000 --defsym SMP=%d --defsym SMPSIZE=%d --defsym CHIPSIZE=%d --defsym CHIPAGA=%d --defsym MAINSIZE=%d --defsym LOADSIZE=%d --defsym IMAGESIZE=%d --defsym AGASIZE=%d --defsym AGALOAD=%d amiga/boot.s -o build/boot.o && %sobjcopy -O binary -j .text build/boot.o build/boot.bin' % (P, SMP, len(sampledata), chip, chip2, syms['_end'] + 19 & ~3, load, len(a), asize, aload, P))
boot = bytearray(open('build/boot.bin', 'rb').read()); assert len(boot) <= 1024
boot += bytes(1024 - len(boot))
s = 0
for (v,) in struct.iter_unpack('>I', boot):
    s += v
    if s > 0xffffffff: s = (s & 0xffffffff) + 1
boot[4:8] = struct.pack('>I', ~s & 0xffffffff)
disk = bytes(boot) + pay + bytes(load - len(pay)) + apack; assert len(disk) <= 901120
T = 158 * 5632; assert len(disk) <= T        # the last cylinder is for the best survival times, see amiga/disk.c
disk += bytes(T - len(disk)) + ((b'ZANAC EX BEST 01' + struct.pack('>I', 1)).ljust(512, b'\0') * 11) + ((b'ZANAC EX BEST 01' + struct.pack('>I', 2)).ljust(512, b'\0') * 11)
assert len(disk) == 901120
open('build/zanac%s.adf' % ('-web' if sys.argv[1:] == ['WEB'] else '_debug' if sys.argv[1:] else ''), 'wb').write(disk)
print('disk: %d of %d used' % (len(disk) if 0 else 1024 + load + len(apack), T)); print('zanac.adf: image %d, %d relocations, chip %d, other memory %d, AGA %d' % (len(a), len(rel), chip2, syms['_end'], asize))
if chip2 + syms['_end'] + asize > 1980000: sys.exit('failed: too large for the AGA pictures on an A1200 with 2 MB: %d' % (chip2 + syms['_end'] + asize))
