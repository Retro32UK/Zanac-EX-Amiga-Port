#!/usr/bin/env python3
"""Puts sky.s on a boot disk, to try it in an emulator or on a real machine: sky.adf. With aga as argument, the 24-bit sky: sky_aga.adf.
Needs the m68k-linux-gnu assembler. Run gradient.py first. There is nothing on the disk but this example."""
import struct, subprocess, sys
aga = 'aga' in sys.argv[1:]; P = 'm68k-linux-gnu-'
def assemble(text, name, *flags):
    open(name + '.tmp.s', 'w').write(text); subprocess.run([P + 'as', '-m68000', *flags, '-o', name + '.tmp.o', name + '.tmp.s'], check=True)
    subprocess.run([P + 'ld', '-Ttext=0', '-e', '0', '--oformat', 'binary', '-o', name + '.tmp.bin', name + '.tmp.o'], check=True); return open(name + '.tmp.bin', 'rb').read()
# the GNU assembler reads Motorola syntax with -M; only the section, the switch and the includes need help
src = open('sky.s').read().replace('\tsection\tsky,code_c\n', '').replace('\tifnd\tAGA\nAGA\tequ\t0\n\tendc\n', 'AGA\tequ\t%d\n' % aga)
for f in ('sky.i', 'sky_aga.i'): src = src.replace('\tinclude\t"%s"\n' % f, open(f).read())
code = assemble(src, 'sky', '-M'); size = len(code) + 511 & ~511
boot = bytearray(assemble('''
	.ascii	"DOS\\0"
	.long	0, 880
	movem.l	%%a1/%%a6,-(%%sp)
	move.l	%%a1,%%a4
	move.l	#%d,%%d0
	move.l	#0x10002,%%d1			| AllocMem: chip memory
	jsr	-198(%%a6)
	move.l	%%d0,%%d7
	beq.s	1f
	move.l	%%a4,%%a1
	move.w	#2,28(%%a1)			| CMD_READ
	move.l	#%d,36(%%a1)
	move.l	%%d7,40(%%a1)
	move.l	#1024,44(%%a1)
	jsr	-456(%%a6)
	move.l	%%a4,%%a1
	move.w	#9,28(%%a1)			| motor off
	clr.l	36(%%a1)
	jsr	-456(%%a6)
	move.l	%%d7,%%a0
	jsr	(%%a0)
1:	movem.l	(%%sp)+,%%a1/%%a6
	moveq	#-1,%%d0
	rts
''' % (size, size), 'boot'))
boot += bytes(1024 - len(boot)); s = 0
for (v,) in struct.iter_unpack('>I', boot):
    s += v
    if s > 0xffffffff: s = (s & 0xffffffff) + 1
boot[4:8] = struct.pack('>I', ~s & 0xffffffff); name = 'sky_aga.adf' if aga else 'sky.adf'
import glob, os
[os.remove(f) for f in glob.glob('*.tmp.*')]
open(name, 'wb').write((bytes(boot) + code).ljust(901120, b'\0')); print('%s: %d bytes of program' % (name, len(code)))
