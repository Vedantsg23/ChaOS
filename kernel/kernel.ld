OUTPUT_FORMAT(elf32-i386)
ENTRY(start_phys)
start_phys = start - 0xC0000000;
SECTIONS {
  . = 0xC0100000;
  image_start = .;
  .text : AT(ADDR(.text) - 0xC0000000) { *(.boot) *(.text .text.*) }
  .rodata : AT(ADDR(.rodata) - 0xC0000000) { *(.rodata .rodata.*) }
  .data : AT(ADDR(.data) - 0xC0000000) { *(.data .data.*) . = ALIGN(4); }
  image_end = .;
  .bss : AT(ADDR(.bss) - 0xC0000000) { bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4096); bss_end = .; }
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
