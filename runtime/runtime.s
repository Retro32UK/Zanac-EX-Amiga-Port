| Machine-independent support for the translated code. 68000 only.
| May destroy d4,d5,d7,a0,a1; keeps everything else unless noted.
	.include "macros.i"
	.text
	.globl	z_exx,z_exaf,z_ldir,z_setbank,z_salta,z_pide

| swap BC,DE,HL with the shadow set
z_exx:	movem.w	%d1-%d3,-(%sp)
	movem.w	z_shadow(%a6),%d1-%d3
	move.w	(%sp)+,z_shadow(%a6)
	move.w	(%sp)+,z_shadow+2(%a6)
	move.w	(%sp)+,z_shadow+4(%a6)
	rts

| swap A and flags with the shadow pair
z_exaf:	move.w	z_afsh(%a6),%d7
	move.w	%d0,z_afsh(%a6)
	move.w	%d7,%d0
	move.w	z_afsh+2(%a6),%d7
	move.w	%d6,z_afsh+2(%a6)
	move.w	%d7,%d6
	rts

| ldir: BC bytes (0 = 64K) from HL to DE, byte by byte so overlaps behave
z_ldir:	move.l	%a5,%a0
	cmp.w	#-16384,%d3
	bge.s	1f
	move.l	%a4,%a0
1:	lea	(%a0,%d3.w),%a0
	lea	(%a5,%d2.w),%a1
	move.w	%d1,%d7
	subq.w	#1,%d7
2:	move.b	(%a0)+,(%a1)+
	dbra	%d7,2b
	add.w	%d1,%d3
	add.w	%d1,%d2
	moveq	#0,%d1
	rts

| put bank A in the 0x8000 window
z_setbank:
	moveq	#7,%d7
	and.b	%d0,%d7
	add.w	%d7,%d7
	add.w	%d7,%d7
	move.l	z_banks(%a6,%d7.w),%a4
	lea	z_vectors,%a0
	move.l	(%a0,%d7.w),z_vec(%a6)
	rts

| jump to entry A of the table at a0; A comes out doubled, as in the original
z_salta:
	moveq	#0,%d7
	move.b	%d0,%d7
	add.w	%d7,%d7
	add.w	%d7,%d7
	add.b	%d0,%d0
	move.l	(%a0,%d7.w),%a0
	jmp	(%a0)

| call routine IY of bank D with A = E, then put the old bank back.
| Flags come back untouched and E holds A, exactly like the original.
z_pide:	move.w	%d6,-(%sp)
	move.b	(-0x3fae,%a5),%d7		| 0xC052: bank in the window
	move.w	%d7,-(%sp)
	move.w	%d2,-(%sp)
	move.b	(%sp)+,%d0			| D
	move.b	%d0,(-0x3fae,%a5)
	bsr	z_setbank
	move.b	%d2,%d0
	move.l	%a3,%d7
	sub.l	%a5,%d7
	add.w	#0x8000,%d7			| offset inside the bank
	add.w	%d7,%d7
	add.w	%d7,%d7
	move.l	z_vec(%a6),%a0
	move.l	(%a0,%d7.w),%a0
	jsr	(%a0)
	move.b	%d0,%d2
	move.w	(%sp)+,%d0
	move.b	%d0,(-0x3fae,%a5)
	bsr	z_setbank
	move.b	%d2,%d0
	move.w	(%sp)+,%d6
	rts
