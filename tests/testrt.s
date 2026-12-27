| Test-only hooks: each one pokes its number at a magic address and the harness does the work.
	.include "macros.i"
	.text
	.globl	z_rnd,z_out,z_outi,z_in,z_unreach,z_ram_e000,t_done
	.globl	bios_0024,bios_0047,bios_0053,bios_0093,bios_0096,bios_0138,bios_013e,bios_0141
	.equ	MAGIC,0xe00000
	.macro	HOOK n
	move.w	#\n,MAGIC
	.endm
t_done:	HOOK	1
	bra.s	t_done
z_unreach:
z_ram_e000:
	HOOK	2
	bra.s	z_unreach
z_rnd:	HOOK	3
	tst.b	%d0
	rts
z_out:	HOOK	4
	rts
z_outi:	HOOK	5
	rts
z_in:	HOOK	6
	rts
bios_0024: HOOK	0x124
	rts
bios_0047: HOOK	0x147
	rts
bios_0053: HOOK	0x153
	rts
bios_0093: HOOK	0x193
	rts
bios_0096: HOOK	0x196
	rts
bios_0138: HOOK	0x238
	rts
bios_013e: HOOK	0x23e
	rts
bios_0141: HOOK	0x241
	rts
| the frame interrupt, for play.c
	.globl	t_irq,b07_4bee_interrupcion
	.weak	b07_4bee_interrupcion
t_irq:	movem.l	%d0-%d7/%a0-%a5,-(%sp)
	move.l	z_shadow(%a6),-(%sp)
	move.l	z_shadow+4(%a6),-(%sp)
	move.w	z_shadow+8(%a6),-(%sp)
	jsr	b07_4bee_interrupcion
	move.w	(%sp)+,z_shadow+8(%a6)
	move.l	(%sp)+,z_shadow+4(%a6)
	move.l	(%sp)+,z_shadow(%a6)
	HOOK	10
	movem.l	(%sp)+,%d0-%d7/%a0-%a5
	rte
