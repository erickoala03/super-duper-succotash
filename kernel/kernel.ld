ENTRY(_start)
SECTIONS {
  . = 0x100000;
  .boot : { *(.boot) }
  . = ALIGN(4096) + 0xC0000000;
  .text   : AT(ADDR(.text)-0xC0000000)   { *(.text*) }
  .rodata ALIGN(4096) : AT(ADDR(.rodata)-0xC0000000) { *(.rodata*) }
  .data   ALIGN(4096) : AT(ADDR(.data)-0xC0000000)   { *(.data*) }
  .bss    ALIGN(4096) : AT(ADDR(.bss)-0xC0000000)    { *(COMMON) *(.bss*) }
  kernel_end = .;
  /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
}
