/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Entered by the stock bootloader at its SRAM copy of flash 0xE430 (0x804C00).
 * Never returns: CPU0 draws, then both cores park reading a bus register. */
.syntax unified
.cpu cortex-m4
.thumb
.section .entry,"ax"
.global _start
.thumb_func
_start:
    cpsid i
    ldr r1, =0x4000000c         @ SYS_CPU_SELECT: bit 0 set on the secondary core
    ldr r1, [r1]
    tst r1, #1
    bne park
    ldr r0, =__stack_top
    mov sp, r0
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    movs r2, #0
1:  cmp r0, r1
    itt lo
    strlo r2, [r0], #4
    blo 1b
    movs r0, #0
    bl hello_main
park:
    ldr r0, =0x40082104         @ a plain `b .` is not a reliable park on this SoC
2:  ldr r1, [r0]
    b 2b
.ltorg
