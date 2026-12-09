/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The stock bootloader copies flash [0xE430, 0xF430) to SRAM 0x804C00 and calls it. */
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x804c00, LENGTH = 0x1000 }
SECTIONS {
    .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > RAM
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    __stack_top = 0x806c00;
    /DISCARD/ : { *(.ARM.*) *(.comment) }
}
