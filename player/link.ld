/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The player runs from SRAM at 0x840000. In ROM USB mode the ROM uses
 * 0x800000-0x806000 and 0x830000-0x83c000; 0x83c000-0x880000 is free, so the
 * host loads the image here. 0x83c000-0x840000 is the host's test mailbox. */
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x840000, LENGTH = 0x40000 }
SECTIONS {
    .text : {
        KEEP(*(.entry))
        *(.text*) *(.rodata*)
        . = ALIGN(512);
        KEEP(*(.vectors))
        *(.data*)
        . = ALIGN(4);
    } > RAM
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    __stack_top = 0x880000;
    __stack_limit = 0x878000;       /* 32 KiB: minimp3 keeps ~16 KiB of scratch on the stack */
    ASSERT(__bss_end <= __stack_limit, "player image and bss overlap the stack")
    /DISCARD/ : { *(.ARM.*) *(.comment) }
}
