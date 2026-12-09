/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The ROM leaves 0x806000..0x808000 unused in recovery mode: code first, 1 KiB stack at the top. */
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x806000, LENGTH = 0x1c00 }
SECTIONS {
    .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > RAM
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    __stack_top = 0x808000;
    /DISCARD/ : { *(.ARM.*) *(.comment) }
}
