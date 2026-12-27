ENTRY(_start)
SECTIONS {
  .image BASE : SUBALIGN(4) { *glue.o(.text) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.banks) }
  _b = .;
  .late select_pic (NOLOAD) : SUBALIGN(4) { *(.bss.late) }
  ASSERT(SIZEOF(.late) <= 27168, "too much is LATE")
  .bss _b : SUBALIGN(4) { *(.bss .bss.* COMMON) }
  .zone : SUBALIGN(4) { *(.zone) }
  _end = .;
}
