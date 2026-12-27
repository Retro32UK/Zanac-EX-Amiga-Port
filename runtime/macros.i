| Interrupt masking: nothing to do until the Amiga interrupt handler exists.
	.macro	Z_DI
	.endm
	.macro	Z_EI
	.endm
| Runtime context, addressed through a6
	.equ	z_sp0,0
	.equ	z_vec,4
	.equ	z_shadow,8
	.equ	z_afsh,14
	.equ	z_banks,18
