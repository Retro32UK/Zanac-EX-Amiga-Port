; The sky on its own: takes the machine over, fades the sky in, waits for the left mouse button, gives everything back.
; Motorola syntax. As a program for the CLI:   vasmm68k_mot -Fhunkexe -o sky sky.s
; As a boot disk with the GNU assembler:       python3 mkdisk.py          (this is how it was tested)
; Any Amiga, PAL. For the 24-bit sky of AGA machines set AGA to 1; that one is shown at once, without the fade.
; Everything is relative to pc and lies in one piece in chip memory, because the copper reads its list there.

	ifnd	AGA
AGA	equ	0
	endc

	section	sky,code_c

start:	movem.l	d2-d7/a2-a6,-(sp)
	move.l	4.w,a6
	lea	gfxname(pc),a1
	moveq	#0,d0
	jsr	-552(a6)		; OpenLibrary: its copper list has to come back at the end
	move.l	d0,d7
	beq	quit
	lea	$dff000,a5
	move.w	$02(a5),d6		; DMA and interrupts as they were
	move.w	$1c(a5),d5
	bsr	vblank
	move.w	#$7fff,$9a(a5)
	move.w	#$7fff,$96(a5)
	move.w	#$7fff,$9c(a5)

	moveq	#0,d4			; begin in the dark
	bsr	fade
	lea	copper(pc),a0
	move.l	a0,$80(a5)
	move.w	d0,$88(a5)
	bsr	vblank
	move.w	#$8280,$96(a5)		; copper only: no bitplanes, no sprites. Colour 0 fills the whole screen

in:	bsr	vblank			; 16 steps, one every second picture
	bsr	vblank
	addq.w	#1,d4
	bsr	fade
	cmp.w	#16,d4
	bne.s	in

mouse:	bsr	vblank
	btst	#6,$bfe001
	bne.s	mouse

	move.w	#$7fff,$96(a5)
	move.l	d7,a1
	move.l	38(a1),$80(a5)		; the system's own copper list
	move.w	d0,$88(a5)
	or.w	#$8000,d6
	move.w	d6,$96(a5)
	or.w	#$c000,d5
	move.w	d5,$9a(a5)
	jsr	-414(a6)		; CloseLibrary
quit:	movem.l	(sp)+,d2-d7/a2-a6
	moveq	#0,d0
	rts

vblank:	move.l	$04(a5),d0		; wait for line 303, where nothing is shown any more
	and.l	#$1ff00,d0
	cmp.l	#303<<8,d0
	bne.s	vblank
v2:	move.l	$04(a5),d0		; and for its end, so that two calls are two pictures
	and.l	#$1ff00,d0
	cmp.l	#303<<8,d0
	beq.s	v2
	rts

; fade: every colour of the sky times d4 / 16, straight into the copper list. d4 = 0 black, 16 as it is.
; The list keeps its length: only the word after each move to colour 0 is written. The true colours are kept in a table,
; which the first call fills from the list itself. All 256 lines take about one picture on a 7 MHz 68000.
fade:	ifeq	AGA
	movem.l	d0-d4/a0-a1,-(sp)
	lea	sky_copper(pc),a0
	lea	true(pc),a1
	tst.w	filled-true(a1)
	bne.s	ready
	move.w	#1,filled-true(a1)
f1:	move.w	(a0)+,d0		; copy the colours out of the list
	cmp.w	#$ffff,d0		; ends at $ffff,$fffe; the wait for line 255 is $ffdf
	beq.s	f3
	move.w	(a0)+,d1
	cmp.w	#$180,d0
	bne.s	f1
	move.w	d1,(a1)+
	bra.s	f1
f3:	lea	sky_copper(pc),a0
	lea	true(pc),a1
ready:	move.w	(a0)+,d0
	cmp.w	#$ffff,d0
	beq.s	f9
	cmp.w	#$180,d0
	beq.s	f4
	addq.l	#2,a0
	bra.s	ready
f4:	move.w	(a1)+,d0
	move.w	d0,d1			; red: $r00 * d4 / 16, cut back to its four bits
	and.w	#$f00,d1
	mulu	d4,d1
	lsr.w	#4,d1
	and.w	#$f00,d1
	move.w	d0,d2			; green
	and.w	#$0f0,d2
	mulu	d4,d2
	lsr.w	#4,d2
	and.w	#$0f0,d2
	and.w	#$00f,d0		; blue
	mulu	d4,d0
	lsr.w	#4,d0
	or.w	d1,d0
	or.w	d2,d0
	move.w	d0,(a0)+
	bra.s	ready
f9:	movem.l	(sp)+,d0-d4/a0-a1
	endc
	rts

gfxname:	dc.b	'graphics.library',0
	even

copper:	dc.w	$01fc,$0000,$0106,$0c00	; AGA machines: plain fetches, plain colours. Older ones ignore both
	dc.w	$0100,$0200		; no bitplanes
	dc.w	$0180,$0000		; black above the sky
	ifeq	AGA
	include	"sky.i"
	endc
	ifne	AGA
	include	"sky_aga.i"
	endc
	dc.w	$ffff,$fffe

true:	ds.w	320
filled:	dc.w	0
	end
