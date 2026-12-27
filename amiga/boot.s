| Boot block: loads the image, puts it in any memory (slow or fast if there is some), relocates and starts it.
	.text
	.ascii	"DOS\0"
	.long	0				| checksum, filled in by mkadf.py
	.long	880
start:	movem.l	%a1/%a6,-(%sp)
	move.l	%a1,%a4
	sub.l	%a3,%a3
	move.w	296(%a6),%d5			| which processor
	moveq	#0,%d7
	move.l	#CHIPSIZE,%d2			| d2: size of the chip block; less with the AGA chips and a 68020, which have sounds of their own
	btst	#1,%d5
	beq.s	again
	move.w	0xdff07c,%d0
	cmp.b	#0xf8,%d0
	bne.s	again
	move.l	#CHIPAGA,%d2
again:	move.l	%d2,%d0
	add.l	#512,%d0
	move.l	#0x10002,%d1			| chip, cleared
	jsr	-198(%a6)
	move.l	%d0,%d6
	beq	fail
	tst.l	%d7
	bne.s	load
	move.l	#MAINSIZE,%d0
	move.l	#0x10000,%d1
	jsr	-198(%a6)
	move.l	%d0,%d7
	bne.s	load
	move.l	322(%a6),%a0			| Kickstart 2 leaves no block that large: take a whole region of slow or fast memory,
5:	move.l	(%a0),%d0			| system and all. It is not needed any more once the disk is read.
	beq	fail
	btst	#1,15(%a0)			| chip memory: no
	bne.s	6f
	move.l	20(%a0),%d7
	addq.l	#7,%d7
	and.w	#0xfff8,%d7
	move.l	24(%a0),%d1
	sub.l	%d7,%d1
	cmp.l	#MAINSIZE,%d1
	bcc.s	load
6:	move.l	%d0,%a0
	bra.s	5b
load:
	move.l	%a4,%a1
	move.w	#2,28(%a1)			| CMD_READ
	move.l	#LOADSIZE,36(%a1)
	move.l	%d6,%d0				| to the end of the block: some of it is unpacked to the middle
	add.l	%d2,%d0
	sub.l	#LOADSIZE,%d0
	move.l	%d0,40(%a1)
	move.l	#1024,44(%a1)
	jsr	-456(%a6)
	tst.b	%d0
	bne	fail
	moveq	#0,%d4				| the AGA chips, and a 68020: its pictures as well, if there is room
	cmp.l	#CHIPSIZE,%d2
	beq.s	noaga
	move.l	#AGASIZE+8,%d0
	move.l	#0x10002,%d1
	jsr	-198(%a6)
	tst.l	%d0
	beq.s	noroom
	addq.l	#7,%d0
	and.w	#0xfff8,%d0
	move.l	%d0,%d4
	move.l	%a4,%a1
	move.w	#2,28(%a1)
	move.l	#AGALOAD,36(%a1)
	move.l	%d4,%d0				| packed: to the end of its room, to be unpacked to the beginning
	add.l	#(AGASIZE-AGALOAD)&~7,%d0
	move.l	%d0,40(%a1)
	move.l	#1024+LOADSIZE,44(%a1)
	jsr	-456(%a6)
	tst.b	%d0
	beq.s	1f
noroom:	move.l	%d6,%a1				| no: as a machine without them, which takes the larger block
	move.l	%d2,%d0
	add.l	#512,%d0
	jsr	-210(%a6)
	moveq	#0,%d4
	move.l	#CHIPSIZE,%d2
	bra	again
1:	move.l	#65536,%d0			| real fast memory as well: room for the light
	move.l	#0x10004,%d1
	jsr	-198(%a6)
	move.l	%d0,%a3
noaga:	move.l	%a4,%a1
	move.w	#9,28(%a1)			| motor off
	clr.l	36(%a1)
	jsr	-456(%a6)
	lea	super(%pc),%a0			| the rest runs from the end of the chip block: Kickstart 2 keeps this one in slow memory
	move.l	%d6,%a5
	add.l	%d2,%a5
	move.l	%a5,%a4				| its end
	move.l	%a5,%a1
	moveq	#(end-super)/4,%d0
7:	move.l	(%a0)+,(%a1)+
	dbra	%d0,7b
	jsr	-30(%a6)
fail:	move.w	#0x700,0xdff180
	bra.s	fail
super:	move	#0x2700,%sr			| from here on the system is gone, and its stack may be
	move.w	#0x7fff,0xdff09a
	move.w	#0x01ff,0xdff096
	move.w	#0x20,0xdff1dc			| later chips: PAL, and everything as on the first Amigas
	move.w	#0,0xdff1fc
	clr.l	0xfc.w
	move.w	#0x0c00,0xdff106
	move.w	#0x0011,0xdff10c
	btst	#0,%d5				| 68010 and later: vectors at 0
	beq.s	8f
	moveq	#0,%d0
	.word	0x4e7b,0x0801			| movec d0,vbr
8:
	move.l	%d6,%a0
	move.l	%a4,%a0
	sub.l	#LOADSIZE,%a0
	move.l	%d7,%a1
	bsr	unpack
	addq.l	#1,%a0				| the relocations are at an even address
	move.l	%a0,%d0
	and.w	#0xfffe,%d0
	move.l	%d0,%a0
	move.l	#(MAINSIZE-IMAGESIZE)/4,%d0	| what the program expects to be zero
1:	clr.l	(%a1)+
	subq.l	#1,%d0
	bne.s	1b
	move.l	%d7,%a1				| relocations: words, distance to the next one
	move.l	%d7,%d1
2:	moveq	#0,%d0
	move.w	(%a0)+,%d0
	beq.s	3f
	add.l	%d0,%a1
	cmp.w	#0xfffe,%d0
	beq.s	2b
	add.l	%d1,(%a1)
	bra.s	2b
3:	move.l	%d6,%a1				| the sounds to their place, and then
	add.l	#SMP,%a1
	tst.l	%d4
	bne.s	3f				| not with AGA
	bsr	unpack
3:	move.l	%d6,%a0				| leave the chip block clean
	move.l	#SMP/4,%d0
4:	clr.l	(%a0)+
	subq.l	#1,%d0
	bne.s	4b
	move.l	%a1,%a0
	move.l	%a4,%d0
	sub.l	%a0,%d0
	lsr.l	#2,%d0
4:	clr.l	(%a0)+
	subq.l	#1,%d0
	bne.s	4b
	tst.l	%d4
	beq.s	5f
	move.l	%d4,%a1
	move.l	%d4,%a0
	add.l	#(AGASIZE-AGALOAD)&~7,%a0
	move.l	%a0,%a6
	bsr	unpack
	move.l	%d6,%a1				| and the better sound effects, over the plain sounds
	add.l	#SMP,%a1
	bsr	unpack
	move.l	#AGALOAD/4,%d0
6:	clr.l	(%a6)+
	subq.l	#1,%d0
	bne.s	6b
5:	btst	#1,%d5				| the program was just written as data: caches must let go of it
	beq.s	0f
	move.l	%sp,%a2
	lea	30f(%pc),%a0			| what a processor does not know is an illegal instruction: vector 4 leads on to the next kind
	move.l	%a0,0x10
	.word	0x4e7a,0x0003			| movec tc,d0: 68040 and 68060 only. Nobody has switched their caches on: that takes a library from the hard disk
	.word	0xf4f8				| cpusha bc
	tst.w	%d0
	bmi.s	1f				| memory management is on, and knows what may be cached
	move.l	#0x0000c040,%d0			| the lowest 16 MB, with chip memory and the chips: never
	.word	0x4e7b,0x0006			| movec d0,dtt0
	move.l	#0x00ffc020,%d0			| the rest: copyback
	.word	0x4e7b,0x0007			| movec d0,dtt1
	.word	0x4e7b,0x0004			| movec d0,itt0
	nop
1:	lea	40f(%pc),%a0
	move.l	%a0,0x10
	.word	0x4e7a,0x1808			| movec pcr,d1: 68060 only
	move.l	%d1,0xfc.w			| for the page that crash() shows
	moveq	#1,%d0				| two instructions at a time
	move.w	%d1,%d2
	lsr.w	#8,%d2				| the first 68060s, up to revision 5, have a fault: a read that overtakes a write may go wrong (I14). Off with it, as Linux does
	cmp.w	#5,%d2
	bhi.s	3f
	moveq	#0x21,%d0
3:	or.l	%d0,%d1
	.word	0x4e7b,0x1808
	move.l	#0xa0c08000,%d0			| data, store buffer, branches (emptied), instructions
	bra.s	2f
40:	move.l	%a2,%sp
	move.l	#0x80008000,%d0
	bra.s	2f
30:	move.l	%a2,%sp
	.word	0x4e7a,0x0002			| 68020, 68030: movec cacr,d0
	or.w	#0x0809,%d0			| emptied, and the one for instructions on
2:	.word	0x4e7b,0x0002
0:	move.l	%d6,%a0
	move.l	%d7,%a1
	move.l	%d4,%d0
	move.l	%a3,%d1
	jmp	(%a1)
 | a0 to a1, see tools/pack.c; uses d0 to d3 and a2, d3 is 255
unpack:	moveq	#0,%d3
	not.b	%d3
1:	moveq	#0,%d1
	move.b	(%a0)+,%d1
	move.l	%d1,%d0
	lsr.w	#4,%d0
	beq.s	3f
	bsr.s	9f
2:	move.b	(%a0)+,(%a1)+
	subq.l	#1,%d0
	bne.s	2b
3:	moveq	#0,%d2
	move.b	(%a0)+,%d2
	lsl.w	#8,%d2
	move.b	(%a0)+,%d2
	tst.w	%d2
	beq.s	8f
	move.l	%a1,%a2
	sub.l	%d2,%a2
	moveq	#15,%d0
	and.l	%d1,%d0
	bsr.s	9f
	addq.l	#4,%d0
4:	move.b	(%a2)+,(%a1)+
	subq.l	#1,%d0
	bne.s	4b
	bra.s	1b
9:	cmp.b	#15,%d0				| 15: more follows
	bne.s	8f
7:	moveq	#0,%d2
	move.b	(%a0)+,%d2
	add.l	%d2,%d0
	cmp.b	%d3,%d2
	beq.s	7b
8:	rts
	.balign	4
end:
