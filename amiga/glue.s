| Start-up, interrupt and the calls between translated code and native.c
	.include "macros.i"
	.text
	.globl	irq6,_start,z_frame,z_cells,z_cmd,z_rnd,z_out,z_outi,z_in,z_unreach,z_ram_e000
	.globl	bios_0024,bios_0047,bios_0053,bios_0093,bios_0096,bios_0138,bios_013e,bios_0141
	.equ	HW,0xdff000
| entered in supervisor mode: a0 chip memory
_start:	lea	zone+0x8000,%a5
	lea	HW,%a4
	move.w	#0x7fff,0x9a(%a4)
	move.w	#0x7fff,0x96(%a4)
	move.w	#0x7fff,0x9c(%a4)
	move	#0x2700,%sr
	lea	stack,%sp
	move.l	%d0,aga
	move.l	%d1,afast			| and fast memory, or 0; the pictures for the AGA chips, or 0
	lea	image_banks+0x14000,%a1			| banks 6 and 7 go to their places
	lea	-0x8000(%a5),%a2
	move.w	#0xfff,%d0
1:	move.l	(%a1)+,(%a2)+
	dbra	%d0,1b
	lea	0x4000(%a5),%a2
	move.w	#0xfff,%d0
1:	move.l	(%a1)+,(%a2)+
	dbra	%d0,1b
	lea	ctx,%a6
	move.l	%sp,z_sp0(%a6)
	move.l	%a5,-(%sp)
	move.l	%a0,-(%sp)
	jsr	init
	addq.l	#8,%sp
	lea	ctx,%a6
| where each bank's 0x8000 would be if it were at its place
	lea	image_banks,%a0
	lea	z_banks(%a6),%a1
	moveq	#4,%d0
	add.l	#0x8000,%a0
1:	move.l	%a0,(%a1)+
	add.l	#0x4000,%a0
	dbra	%d0,1b
	clr.l	(%a1)+
	move.l	%a5,(%a1)+
	clr.l	(%a1)+
	moveq	#0,%d0
	jsr	z_setbank
	move.w	#0xf3c3,(%a5)			| the first bytes of the MSX's own ROM, which the game reads by mistake
	move.b	#0x98,6(%a5)
	move.b	#0x98,7(%a5)
	move.b	#0x60,-0x0c20(%a5)
	lea	irq3,%a0
	move.l	%a0,0x6c.w
	lea	irqx,%a0
	move.l	%a0,0x64.w
	move.l	%a0,0x68.w
	move.l	%a0,0x70.w
	move.l	%a0,0x74.w
	lea	irq6,%a0
	move.l	%a0,0x78.w
	lea	traps,%a0			| what must never happen: errors 2 to 11, and 61, an instruction that only older processors have
	lea	8.w,%a1
	moveq	#9,%d0
1:	move.l	%a0,(%a1)+
	addq.l	#4,%a0
	dbra	%d0,1b
	move.l	%a0,0xf4.w
	move.l	%a5,%a2
	move.l	%a5,%a3
	moveq	#0,%d1
	moveq	#0,%d2
	moveq	#0,%d3
	moveq	#0,%d6
	move.w	#0xe020,HW+0x9a
	move	#0x2000,%sr
	jmp	b07_4100_arranque
	.globl	__mulsi3			| 32 x 32 bits, for the compiler
__mulsi3:
	move.w	4(%sp),%d0
	mulu	10(%sp),%d0
	move.w	6(%sp),%d1
	mulu	8(%sp),%d1
	add.w	%d1,%d0
	swap	%d0
	clr.w	%d0
	move.w	6(%sp),%d1
	mulu	10(%sp),%d1
	add.l	%d1,%d0
	rts
traps:	.rept	11				| number from the place it was called from
	bsr.w	trap
	.endr
trap:	move	#0x2700,%sr
	move.l	(%sp)+,%d0
	sub.l	#traps-4,%d0
	lsr.l	#2,%d0
	move.l	%sp,-(%sp)
	move.l	%d0,-(%sp)
	jsr	crash
	.globl	frame3,frame6,stack
irq6:	movem.l	%d0-%d2/%a0-%a1,-(%sp)
	lea	20(%sp),%a0
	move.l	%a0,frame6
	jsr	music6
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	rte
	.ifdef	WEB
| sleeps until the vertical blank has asked for its interrupt; whoever calls this looks at the request, so it stays
	.globl	nap
nap:	move.w	HW+0x1c,%d0
	btst	#6,%d0				| the queue of blits is at work: no sleep
	bne.s	9f
	move	%sr,-(%sp)
	move	#0x2700,%sr
	move.l	0x6c.w,-(%sp)
	move.l	#napirq,0x6c.w
	move.w	#0xc020,HW+0x9a
1:	move	#0x2700,%sr			| nothing can come between the look and the sleep
	btst	#5,HW+0x1f
	bne.s	2f
	stop	#0x2200
	bra.s	1b
2:	move.w	#0x4020,HW+0x9a
	move.l	(%sp)+,0x6c.w
	or.w	#0x8000,%d0
	move.w	%d0,HW+0x9a
	move	(%sp)+,%sr
9:	rts
napirq:	move.w	#0x0020,HW+0x9a
	rte
	.endif
irqx:	move.w	#0x1fdf,HW+0x9c
	rte

irq3:	btst	#5,HW+0x1f			| not the vertical blank: the blitter is done, AGA machines only
	bne.s	1f
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	jsr	qnext
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte
1:	movem.l	%d0-%d7/%a0-%a6,-(%sp)
	move.w	#0x0020,HW+0x9c
	move.l	%sp,%d7				| the game leaves the stack at any even address: the 68020 wants multiples of 4
	moveq	#3,%d6
	and.l	%d7,%d6
	sub.l	%d6,%sp
	move.l	%d7,-(%sp)
	add.l	#60,%d7				| what was interrupted
	move.l	%d7,frame3
	lea	ctx,%a6
	move.l	zz,%a5
	jsr	vbl
	btst	#5,-0x0c20(%a5)			| 0xF3E0: does the game want its interrupt?
	beq.s	1f
	move.l	z_shadow(%a6),-(%sp)
	move.l	z_shadow+4(%a6),-(%sp)
	move.w	z_shadow+8(%a6),-(%sp)
	clr.w	-(%sp)
	jsr	b07_4bee_interrupcion
	addq.l	#2,%sp
	move.w	(%sp)+,z_shadow+8(%a6)
	move.l	(%sp)+,z_shadow+4(%a6)
	move.l	(%sp)+,z_shadow(%a6)
1:	jsr	vblend
	move.l	(%sp),%sp
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
	rte

	.globl	z_music				| the game's music code, for the pages of player.c: what (0 silence, 1 begin a tune, 2 one picture), number of the tune
z_music:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movem.l	48(%sp),%d3-%d4
	lea	ctx,%a6
	move.l	zz,%a5
	move.l	z_vec(%a6),-(%sp)
	move.l	z_shadow(%a6),-(%sp)
	move.l	z_shadow+4(%a6),-(%sp)
	move.w	z_shadow+8(%a6),-(%sp)
	clr.w	-(%sp)
	moveq	#0,%d0
	jsr	z_setbank
	move.l	%a5,%a2
	move.l	%a5,%a3
	move.w	%d3,%d7
	move.w	%d4,%d0
	moveq	#0,%d1
	moveq	#0,%d2
	moveq	#0,%d3
	moveq	#0,%d6
	subq.w	#1,%d7
	beq.s	1f
	bpl.s	2f
	jsr	b00_abc5_reinicia
	bra.s	3f
1:	jsr	b00_abe5_sonido
	bra.s	3f
2:	jsr	b00_a87a_musica
3:	addq.l	#2,%sp
	move.w	(%sp)+,z_shadow+8(%a6)
	move.l	(%sp)+,z_shadow+4(%a6)
	move.l	(%sp)+,z_shadow(%a6)
	move.l	(%sp)+,z_vec(%a6)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

| the first half of the game's interrupt routine: one more frame, sprites on the screen
z_frame:
	bclr	#5,-0x0c20(%a5)
	addq.b	#1,-0x3fdf(%a5)
	clr.b	-0x3faf(%a5)
	tst.b	over				| more than eight sprites on a line
	beq.s	2f
	bset	#0,-0x3f85(%a5)
	clr.b	over
2:	btst	#4,vr
	beq.s	1f
	jsr	render
1:	rts

| row of background cells: HL tiles; in the other set B how many, H x, L y
z_cells:
	clr.b	-0x3faf(%a5)
	moveq	#0,%d0
	move.w	z_shadow+4(%a6),%d0
	move.l	%d0,-(%sp)
	moveq	#0,%d0
	move.b	z_shadow(%a6),%d0
	move.l	%d0,-(%sp)
	pea	(%a5,%d3.w)
	jsr	cells
	lea	12(%sp),%sp
	rts

| video command: HL -> registers 32 to 44, E 45, D 46
z_cmd:	lea	(%a5,%d3.w),%a0
	cmp.w	#-16384,%d3
	bge.s	1f
	lea	(%a4,%d3.w),%a0
1:	lea	vr+32,%a1
	moveq	#12,%d7
2:	move.b	(%a0)+,(%a1)+
	dbra	%d7,2b
	add.w	#13,%d3
	move.b	%d2,(%a1)
	move.w	%d2,%d7
	lsr.w	#8,%d7
	move.w	%d7,-(%sp)
	clr.w	-(%sp)
	pea	46.w
	jsr	wreg
	addq.l	#8,%sp
	move.w	#0x8b9b,%d1
	moveq	#1,%d0
	clr.b	-0x3faf(%a5)
	rts

z_outi:	move.l	%d0,-(%sp)
	lea	(%a5,%d3.w),%a0
	cmp.w	#-16384,%d3
	bge.s	1f
	lea	(%a4,%d3.w),%a0
1:	moveq	#0,%d5
	move.b	(%a0),%d5
	addq.w	#1,%d3
	sub.w	#0x100,%d1
	bra.s	2f
z_out:	move.l	%d0,-(%sp)
2:	move.w	%d1,-(%sp)
	move.w	%d5,-(%sp)
	clr.w	-(%sp)
	move.w	%d1,-(%sp)
	clr.w	-(%sp)
	jsr	vout
	addq.l	#8,%sp
	move.w	(%sp)+,%d1
	move.l	(%sp)+,%d0
	rts
z_in:	moveq	#0,%d5
	rts
	.ifdef	PROF				| the same game every time, to compare speeds
z_rnd:	move.w	rseed,%d0
	mulu	#25173,%d0
	add.w	#13849,%d0
	move.w	%d0,rseed
	lsr.w	#5,%d0
	tst.b	%d0
	rts
	.endif
z_rn2:	move.b	HW+7,%d0
	add.b	rseed,%d0
	add.b	frames+1,%d0
	move.b	%d0,rseed
	tst.b	%d0
	rts
	.ifndef	PROF
	.set	z_rnd,z_rn2
	.endif
	.globl	rseed

bios_0024:
	rts
bios_0047:					| register C := B
	move.w	%d1,%d7
	and.w	#63,%d7
	move.w	%d1,-(%sp)
	move.b	(%sp)+,%d5
	cmp.w	#1,%d7
	bne.s	1f
	move.b	%d5,-0x0c20(%a5)
	clr.b	have
	rts
1:	clr.b	have
	cmp.w	#8,%d7
	bcc.s	2f
	lea	-0x0c21(%a5),%a0
	move.b	%d5,(%a0,%d7.w)
	bra.s	3f
2:	cmp.w	#24,%d7
	bcc.s	3f
	lea	-0x21(%a5),%a0			| 0xFFE7 is register 8
	move.b	%d5,(%a0,%d7.w)
3:	move.l	%d0,-(%sp)
	move.w	%d1,-(%sp)
	and.w	#255,%d5
	move.w	%d5,-(%sp)
	clr.w	-(%sp)
	move.w	%d7,-(%sp)
	clr.w	-(%sp)
	jsr	wreg
	addq.l	#8,%sp
	move.w	(%sp)+,%d1
	move.l	(%sp)+,%d0
	rts
bios_0053:
	move.w	%d3,%d7
	and.w	#0x3fff,%d7
	move.w	%d7,vaddr
	clr.b	have
	clr.b	vr+14
	rts
bios_0093:
	moveq	#15,%d7
	and.w	%d0,%d7
	lea	psg,%a0
	move.b	%d2,(%a0,%d7.w)
	rts
bios_0096:
	lea	psgread,%a0
	bra.s	1f
bios_0141:
	lea	matrix,%a0
1:	move.w	%d1,-(%sp)
	move.w	%d0,-(%sp)
	clr.w	-(%sp)
	jsr	(%a0)
	addq.l	#4,%sp
	move.w	(%sp)+,%d1
	rts
bios_0138:
	moveq	#0,%d0
	rts
bios_013e:
	move.b	#0x80,%d0
	rts
| should never happen: red screen, address of the caller kept
z_unreach:
z_ram_e000:
	move.l	(%sp),lost
	move	#0x2700,%sr
	move.l	%sp,-(%sp)
	pea	99.w
	jsr	crash

	.bss
	.even
	.globl	ctx,lost
ctx:	.space	64
lost:	.space	4
frame3:	.space	4
frame6:	.space	4
rseed:	.space	2
	.space	4096
	.balign	4
stack:

	.section .banks,"a"
	.globl	image_banks
image_banks:
	.incbin	"build/banks.bin"
	.globl	intro_pic,pats,turn,aold
intro_pic:				| shown once; after that its place is used by three tables
	.set	pats,intro_pic
	.set	turn,intro_pic+0x2000
	.set	aold,intro_pic+0x3000
	.incbin	"build/intro.bin"
	.balign	4
	.globl	gfx_bin
gfx_bin:
	.incbin	"build/gfx.bin"
	.globl	z_hell
z_hell:	tst.b	bhell
	beq.s	1f
	movem.l	%d0-%d7/%a0-%a6,-(%sp)
	tst.l	aga
	beq.s	2f
	jsr	hell__20
	bra.s	3f
2:	jsr	hell
3:
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
1:	rts
	.balign	4
	.globl	metal_bin,select_pic,music_bin,samples_bin,sfx_bin
select_pic:
	.incbin	"build/select.bin"
	.balign	4
music_bin:
	.incbin	"build/music.bin"
	.balign	4
metal_bin:
	.incbin	"build/metal.bin"
	.balign	4
samples_bin:
	.incbin	"build/samples.head"
	.balign	4
sfx_bin:
	.incbin	"build/sfx.head"
	.balign	4
	.globl	slop_bin,slop_end
slop_bin:
	.incbin	"build/slop.bin"
slop_end:
	.section .zone,"aw",@nobits
	.globl	zone
zone:	.space	0x10000

| ---- the blitter's two loops, called from render(). Both wait only when all is ready for the next blit
	.text
	.balign	4
	.globl	putback,drawbobs
putback:				| (first, end, vram, buffer + 4): the ground back over what was drawn last time
	movem.l	%d2/%a2-%a4,-(%sp)
	movem.l	20(%sp),%a0/%a2-%a4
	lea	HW,%a1
	bra.s	3f
1:	moveq	#0,%d0
	move.w	(%a0)+,%d0
	add.l	%a3,%d0
	moveq	#0,%d1
	move.w	(%a0)+,%d1
	add.l	%a4,%d1
	move.w	(%a0)+,%d2
	addq.l	#2,%a0
2:	btst	#6,2(%a1)
	bne.s	2b
	move.l	%d0,0x50(%a1)
	move.l	%d1,0x54(%a1)
	move.w	%d2,0x58(%a1)
3:	cmp.l	%a2,%a0
	bne.s	1b
	movem.l	(%sp)+,%d2/%a2-%a4
	rts

	.macro	PLACE				| row in d1, bytes in d2: writes down both places and the size in d0, leaves the target in d6 and a6
	lsl.w	#5,%d1
	move.w	%d1,%d4
	lsl.w	#2,%d1				| row * 128
	add.w	%d1,%d4				| row * 160
	add.w	%d2,%d1
	add.w	%d2,%d4
	move.w	%d1,(%a2)+
	move.w	%d4,(%a2)+
	move.w	%d0,(%a2)+
	addq.l	#2,%a2
	moveq	#0,%d6
	move.w	%d4,%d6
	add.l	%a3,%d6
	.endm
drawbobs:				| (list, end, olds, buffer + 4): the objects, last one first; returns the end of olds
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movem.l	48(%sp),%d7/%a0/%a2/%a3
	lea	HW,%a1
	bra	3f
1:	lea	-12(%a0),%a0
	move.l	(%a0),%a4
	move.w	4(%a0),%d1
	move.w	6(%a0),%d2
	move.w	8(%a0),%d0
	moveq	#15,%d3
	and.w	%d2,%d3
	ror.w	#4,%d3				| the shift
	lsr.w	#4,%d2
	add.w	%d2,%d2
	lea	128(%a4),%a5			| the mask
	move.w	10(%a0),%d6
	add.w	%d1,%d6
	cmp.w	#256,%d6
	bhi.s	4f
	PLACE
	move.l	%d6,%a6
2:	btst	#6,2(%a1)
	bne.s	2b
	move.w	%d3,0x42(%a1)
	or.w	#0x0fca,%d3
	move.w	%d3,0x40(%a1)
	movem.l	%d6/%a4-%a6,0x48(%a1)
	move.w	%d0,0x58(%a1)
3:	cmp.l	%d7,%a0
	bne.s	1b
	move.l	%a2,%a0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
4:	move.w	#256,%d6			| the buffer ends within it: two pieces
	sub.w	%d1,%d6
	lsl.w	#8,%d6
	move.w	%d0,%d5
	sub.w	%d6,%d5
	move.w	%d6,%d0
	addq.w	#2,%d0
	PLACE
	move.l	%d6,%a6
5:	btst	#6,2(%a1)
	bne.s	5b
	move.w	%d3,0x42(%a1)
	or.w	#0x0fca,%d3
	move.w	%d3,0x40(%a1)
	movem.l	%d6/%a4-%a6,0x48(%a1)
	move.w	%d0,0x58(%a1)
	moveq	#0,%d1
	move.w	%d5,%d0
	PLACE
6:	btst	#6,2(%a1)
	bne.s	6b
	move.l	%d6,0x48(%a1)
	move.l	%d6,0x54(%a1)
	move.w	%d0,0x58(%a1)
	bra	3b

	.balign	4
	.globl	light
light:	movem.l	%d2-%d7/%a2,-(%sp)		| (picture): light from above on a shape: see enhance.c
	move.l	32(%sp),%a0
	lea	128(%a0),%a1
	moveq	#0,%d0				| less than 9 rows: a shot, stays as it is
	moveq	#15,%d1
1:	tst.w	(%a1)
	beq.s	2f
	addq.w	#1,%d0
2:	addq.l	#8,%a1
	dbra	%d1,1b
	cmp.w	#9,%d0
	bcs	9f
	lea	120(%a0),%a2			| the last row
	moveq	#0,%d7				| the mask of the row above
3:	move.w	128(%a0),%d0
	beq	8f
	moveq	#0,%d6				| and of the one below
	cmp.l	%a2,%a0
	beq.s	4f
	move.w	136(%a0),%d6
4:	move.w	%d0,%d1
	lsr.w	#1,%d1
	move.w	%d0,%d2
	add.w	%d2,%d2
	and.w	%d6,%d2
	not.w	%d2
	and.w	%d0,%d2
	and.w	%d1,%d2
	move.w	%d1,%d3
	lsr.w	#1,%d3
	and.w	%d3,%d2				| e
	and.w	%d1,%d7
	not.w	%d7
	and.w	%d0,%d7
	move.w	%d2,%d3
	not.w	%d3
	and.w	%d3,%d7				| h
	move.w	%d0,%a1
	movem.w	(%a0),%d3-%d6
	not.w	%d6
	move.w	%d3,%d0
	not.w	%d0
	and.w	%d4,%d0
	and.w	%d5,%d0
	and.w	%d6,%d0				| x6
	move.w	%d2,%d1
	or.w	%d7,%d1
	and.w	%d0,%d1				| what of it is lit
	and.w	%d2,%d0
	and.w	%d3,%d7
	and.w	%d5,%d7
	and.w	%d6,%d7
	not.w	%d4
	and.w	%d4,%d7				| x5
	and.w	%d2,%d6
	and.w	%d3,%d6
	move.w	%d5,%d2
	not.w	%d2
	and.w	%d4,%d2
	and.w	%d6,%d2				| x1
	and.w	%d5,%d6				| x7
	not.w	%d4
	or.w	%d0,%d6
	not.w	%d6
	and.w	%d6,%d4
	or.w	%d7,%d4
	not.w	%d0
	and.w	%d0,%d5
	or.w	%d2,6(%a0)
	not.w	%d2
	or.w	%d1,%d3
	and.w	%d2,%d3
	movem.w	%d3-%d5,(%a0)
	move.w	%a1,%d0
8:	move.w	%d0,%d7
	addq.l	#8,%a0
	cmp.l	%a0,%a2
	bcc	3b
9:	movem.l	(%sp)+,%d2-%d7/%a2
	rts

| the weapon that runs round the ship: one step of its circle, or two halves of one
	.text
	.globl	z_drone,z_half
z_drone:
	tst.b	dhalf
	jne	1f
	addq.b	#1,18(%a2)
	tst.b	gmode
	jeq	3f
	tst.b	asmsx
	jne	3f
	move.b	#1,dhalf
	move.b	#1,dnow
	rts
1:	clr.b	dhalf			| the second half
	move.b	#2,dnow
	rts
3:	clr.b	dnow
	rts
z_half:	tst.b	dnow
	jeq	2f
	cmp.b	#2,dnow
	jne	1f
	addq.w	#1,%d3
1:	asr.w	#1,%d3
2:	rts
	.bss
	.globl	asmsx
dhalf:	.ds.b	1
dnow:	.ds.b	1
asmsx:	.ds.b	1			| for the tests: everything at the speed of the original
	.even
	.text
