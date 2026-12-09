/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Two entries at fixed offsets from the load address (0x840000):
 *   +0  test: called by the ROM's RUNRAM with r4 = USB descriptor; runs one
 *       test op on our own stack, writes a 64-byte reply and returns.
 *   +4  run: takes the machine over and never returns. RUNRAM calls it from
 *       inside the ROM's USB interrupt handler, so it first exception-returns
 *       into thread mode (else our own interrupts could not preempt it). */
.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb
.section .entry,"ax"
.global _start
_start:
    b.w test_entry
    b.w run_entry

.thumb_func
test_entry:
    push {r4-r11, lr}
    mov r5, sp
    ldr r0, =__stack_top
    mov sp, r0
    push {r4, r5}
    mov r0, r4
    bl test_main
    pop {r4, r5}
    mov sp, r5
    movs r1, #64
    strh r1, [r4, #6]
    pop {r4-r11, pc}

.thumb_func
run_entry:
    cpsid i
    ldr r0, =0xE000ED88         /* CPACR: CP10/CP11 full access (FPU) */
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)
    str r1, [r0]
    ldr r0, =0xE000EF34         /* FPCCR: drop any pending lazy FP state */
    ldr r1, [r0]
    bic r1, r1, #1
    str r1, [r0]
    dsb
    isb
    ldr r0, =__stack_top
    mrs r1, ipsr
    cbz r1, 1f
    /* Handler mode: allow thread mode with exceptions still active, then
     * return from the ROM's exception into run_thread with a fresh frame. */
    ldr r2, =0xE000ED14         /* CCR.NONBASETHRDENA */
    ldr r3, [r2]
    orr r3, r3, #1
    str r3, [r2]
    sub r0, r0, #32
    movs r1, #0
    str r1, [r0, #0]
    str r1, [r0, #4]
    str r1, [r0, #8]
    str r1, [r0, #12]
    str r1, [r0, #16]
    str r1, [r0, #20]
    ldr r1, =run_thread
    bic r1, r1, #1
    str r1, [r0, #24]           /* return address */
    mov r1, #0x01000000         /* xPSR: Thumb */
    str r1, [r0, #28]
    msr msp, r0
    ldr lr, =0xFFFFFFF9         /* thread mode, main stack, basic frame */
    bx lr
1:  msr msp, r0
    b run_thread

.thumb_func
run_thread:
    ldr r0, =__stack_top
    msr msp, r0
    movs r0, #0
    msr control, r0
    isb
    bl run_main
2:  b 2b
.ltorg
