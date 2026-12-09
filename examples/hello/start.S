/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Called by the boot ROM's RUNRAM with r4 = its USB descriptor (0x800de8):
 * switch to our stack, zero .bss, run hello_main, publish a 64-byte reply. */
.syntax unified
.cpu cortex-m4
.thumb
.section .entry,"ax"
.global _start
.thumb_func
_start:
    push {r4-r11, lr}
    ldr r1, =0x800de8
    cmp r4, r1
    bne 2f
    mov r5, sp
    ldr r0, =__stack_top
    mov sp, r0
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    movs r2, #0
1:  cmp r0, r1
    itt lo
    strlo r2, [r0], #4
    blo 1b
    mov r0, r4
    bl hello_main
    mov sp, r5
    movs r1, #64
    strh r1, [r4, #6]
2:  pop {r4-r11, pc}
.ltorg
